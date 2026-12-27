#include "LevelOpener.hpp"

using namespace geode::prelude;

namespace atlas::levels {
    namespace {
        // Lives (retained) until GD answers. Registered as GameLevelManager::m_levelDownloadDelegate, which is
        // the same slot LevelInfoLayer uses, so it is cleared again before this object goes away.
        class Downloader : public CCObject, public LevelDownloadDelegate {
        public:
            std::function<void(GJGameLevel*)> m_cb;
            bool m_done = false;
            int m_id = 0;

            static Downloader*& active() {
                static Downloader* d = nullptr;
                return d;
            }

            ~Downloader() override {
                this->unregister();
            }

            void unregister() {
                auto glm = GameLevelManager::sharedState();
                if (glm && glm->m_levelDownloadDelegate == static_cast<LevelDownloadDelegate*>(this)) {
                    glm->m_levelDownloadDelegate = nullptr;
                }
            }

            void finish(GJGameLevel* level) {
                if (m_done) return;
                // A response for another level (e.g. an older request) must not complete this one.
                if (level && level->m_levelID.value() != m_id) return;
                m_done = true;
                this->unregister();
                if (active() == this) active() = nullptr;
                auto cb = std::move(m_cb);
                if (cb) {
                    Ref<GJGameLevel> keep = level;
                    // Leave GD's response handler first, then switch scenes.
                    geode::queueInMainThread([cb = std::move(cb), keep] { cb(keep.data()); });
                }
                this->release(); // drops the creation reference from download()
            }

            void levelDownloadFinished(GJGameLevel* level) override { this->finish(level); }
            void levelDownloadFailed(int) override { this->finish(nullptr); }
        };
    }

    GJGameLevel* savedWithData(int id) {
        auto glm = GameLevelManager::sharedState();
        if (!glm || id <= 0) return nullptr;
        auto level = glm->getSavedLevel(id);
        if (level && !level->m_levelString.empty()) return level;
        return nullptr;
    }

    void play(GJGameLevel* level) {
        if (!level) return;
        CCDirector::sharedDirector()->replaceScene(CCTransitionFade::create(0.5f, PlayLayer::scene(level, false)));
    }

    void openInfo(GJGameLevel* level) {
        if (!level) return;
        CCDirector::sharedDirector()->pushScene(CCTransitionFade::create(0.5f, LevelInfoLayer::scene(level, false)));
    }

    void openBrowserSearch(int id) {
        auto search = GJSearchObject::create(SearchType::Search, std::to_string(id));
        CCDirector::sharedDirector()->pushScene(CCTransitionFade::create(0.5f, LevelBrowserLayer::scene(search)));
    }

    void download(int id, std::function<void(GJGameLevel*)> cb) {
        auto glm = GameLevelManager::sharedState();
        if (!glm || id <= 0) {
            geode::queueInMainThread([cb = std::move(cb)] { cb(nullptr); });
            return;
        }
        // Drop the callback of an older pending request (it may still arrive, nobody listens any more).
        if (auto old = Downloader::active()) {
            old->m_cb = nullptr;
            old->m_done = true;
            old->unregister();
            Downloader::active() = nullptr;
            old->release();
        }
        auto d = new Downloader();
        d->m_cb = std::move(cb);
        d->m_id = id; // the creation reference is released in finish()
        Downloader::active() = d;
        glm->m_levelDownloadDelegate = d;
        glm->downloadLevel(id, false, 0);
    }
}
