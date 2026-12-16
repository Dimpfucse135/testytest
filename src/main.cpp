#include <Geode/Geode.hpp>
#include <Geode/modify/PlayerObject.hpp>
#include <Geode/modify/PlayLayer.hpp>

using namespace geode::prelude;

static bool isEnabled() {
    return Mod::get()->getSettingValue<bool>("enabled");
}

// Keep vertical velocity the same across every gravity switch.
class $modify(PlayerObject) {
    void flipGravity(bool flip, bool noEffects) {
        bool wasUpsideDown = m_isUpsideDown;
        double velocity = m_yVelocity;

        PlayerObject::flipGravity(flip, noEffects);

        // Only act on a real switch, during gameplay, while alive.
        if (isEnabled() && PlayLayer::get() && !m_isDead && wasUpsideDown != m_isUpsideDown) {
            m_yVelocity = velocity;
        }
    }
};

// Safe mode: the mod changes physics, so don't save progress while it is on.
class $modify(PlayLayer) {
    void destroyPlayer(PlayerObject* player, GameObject* object) {
        bool testMode = m_isTestMode;
        if (isEnabled()) m_isTestMode = true;
        PlayLayer::destroyPlayer(player, object);
        m_isTestMode = testMode;
    }

    void levelComplete() {
        bool testMode = m_isTestMode;
        if (isEnabled()) m_isTestMode = true;
        PlayLayer::levelComplete();
        m_isTestMode = testMode;
    }
};
