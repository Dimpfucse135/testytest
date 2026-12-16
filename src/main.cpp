#include <Geode/Geode.hpp>
#include <Geode/modify/GJBaseGameLayer.hpp>
#include <Geode/modify/PauseLayer.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include "logic.hpp"

using namespace geode::prelude;

// Geode 4 builds GD 2.2074, Geode 5 builds GD 2.2081
#define BOT_NEW_GD (GEODE_COMP_GD_VERSION >= 22081)

// ---------------------------------------------------------------- settings

struct Config {
    bool ufo, gravity, wave, clicker, onlyHeld, safe;
    int hold, release, tightness, ufoDelay, waveLead;
};

static Config& config() {
    static Config c = [] {
        auto mod = Mod::get();
        return Config {
            mod->getSavedValue<bool>("ufo", false),
            mod->getSavedValue<bool>("gravity", false),
            mod->getSavedValue<bool>("wave", false),
            mod->getSavedValue<bool>("clicker", false),
            mod->getSavedValue<bool>("only-held", true),
            mod->getSavedValue<bool>("safe", true),
            mod->getSavedValue<int>("hold", 2),
            mod->getSavedValue<int>("release", 2),
            mod->getSavedValue<int>("tightness", 60),
            mod->getSavedValue<int>("ufo-delay", 12),
            mod->getSavedValue<int>("wave-lead", 3),
        };
    }();
    return c;
}

static void saveConfig() {
    auto mod = Mod::get();
    auto& c = config();
    mod->setSavedValue("ufo", c.ufo);
    mod->setSavedValue("gravity", c.gravity);
    mod->setSavedValue("wave", c.wave);
    mod->setSavedValue("clicker", c.clicker);
    mod->setSavedValue("only-held", c.onlyHeld);
    mod->setSavedValue("safe", c.safe);
    mod->setSavedValue("hold", c.hold);
    mod->setSavedValue("release", c.release);
    mod->setSavedValue("tightness", c.tightness);
    mod->setSavedValue("ufo-delay", c.ufoDelay);
    mod->setSavedValue("wave-lead", c.waveLead);
}

// ---------------------------------------------------------------- the bots

static constexpr int JUMP = 1; // PlayerButton::Jump

class $modify(BotLayer, GJBaseGameLayer) {
    struct Fields {
        bool held[2] = { false, false }; // what your finger/mouse is doing
        bool sent[2] = { false, false }; // what the game has been told
        bool sending = false;
        bool resetting = false;
        bool botOwns = false;            // a bot is steering player 1
        bool tapRelease = false;
        bool usedPlayer2 = false;
        bool assisted = false;           // used by safe mode
        int cooldown = 0;
        float lastY = 0.f;
        float lastCenter = 0.f;
        bool hasLast = false;
        bool hasCenter = false;
        logic::Clicker clicker;
        bool cached = false;
        std::vector<GameObject*> obstacles;
        std::vector<GameObject*> orbs;
    };

    bool isPlaying() {
        auto play = PlayLayer::get();
        return play && static_cast<GJBaseGameLayer*>(play) == this;
    }

    bool inverted(PlayerObject* player) {
        return config().gravity && player && player->m_isUpsideDown;
    }

    void send(int index, bool down) {
        auto f = m_fields.self();
        if (f->sent[index] == down) return;
        f->sent[index] = down;
        f->sending = true;
        this->handleButton(down, JUMP, index == 0);
        f->sending = false;
    }

    void handleButton(bool down, int button, bool isPlayer1) {
        if (button != JUMP || !this->isPlaying()) {
            return GJBaseGameLayer::handleButton(down, button, isPlayer1);
        }
        auto f = m_fields.self();
        if (f->sending || f->resetting) {
            return GJBaseGameLayer::handleButton(down, button, isPlayer1);
        }

        int index = isPlayer1 ? 0 : 1;
        f->held[index] = down;
        if (!isPlayer1) f->usedPlayer2 = true;

        // the autoclicker or a bot decides what player 1 does on the next step
        if (isPlayer1 && (f->botOwns || config().clicker)) return;

        bool out = down != this->inverted(isPlayer1 ? m_player1 : m_player2);
        f->sent[index] = out;
        GJBaseGameLayer::handleButton(out, button, isPlayer1);
    }

    void cacheObjects() {
        auto f = m_fields.self();
        if (f->cached || !m_objects) return;
        f->cached = true;
        for (unsigned int i = 0; i < m_objects->count(); i++) {
            auto object = static_cast<GameObject*>(m_objects->objectAtIndex(i));
            switch (object->m_objectType) {
                case GameObjectType::Solid:
                case GameObjectType::Slope:
                case GameObjectType::Hazard:
                case GameObjectType::AnimatedHazard:
                    f->obstacles.push_back(object);
                    break;
                case GameObjectType::DropRing: // black orb
                    f->orbs.push_back(object);
                    break;
                default: break;
            }
        }
    }

    std::vector<logic::Box> boxesNear(float x) {
        std::vector<logic::Box> boxes;
        for (auto object : m_fields->obstacles) {
            if (object->m_isGroupDisabled) continue;
            auto pos = object->getRealPosition();
            if (std::abs(pos.x - x) > 300.f) continue;

            float radius = object->m_objectRadius *
                std::max(std::abs(object->getScaleX()), std::abs(object->getScaleY()));
            if (radius > 0.f) { // saws are circles
                boxes.push_back({ pos.x - radius, pos.x + radius, pos.y - radius, pos.y + radius });
            }
            else {
                auto rect = object->getObjectRect();
                boxes.push_back({ rect.getMinX(), rect.getMaxX(), rect.getMinY(), rect.getMaxY() });
            }
        }
        return boxes;
    }

    GameObject* nearestMultiOrb(CCPoint from) {
        GameObject* best = nullptr;
        float bestDistance = 120.f;
        for (auto object : m_fields->orbs) {
            if (object->m_isGroupDisabled) continue;
            if (!static_cast<EffectGameObject*>(object)->m_isMultiActivate) continue;
            auto pos = object->getRealPosition();
            if (std::abs(pos.x - from.x) > 90.f) continue;
            float distance = ccpDistance(pos, from);
            if (distance < bestDistance) {
                bestDistance = distance;
                best = object;
            }
        }
        return best;
    }

    bool runUfo(PlayerObject* player, CCPoint pos, float dy) {
        auto f = m_fields.self();
        auto orb = this->nearestMultiOrb(pos);
        if (!orb) return false;

        if (!f->botOwns) { // taking over: start from a released button
            f->botOwns = true;
            this->send(0, false);
        }
        f->assisted = true;

        if (f->tapRelease) {
            f->tapRelease = false;
            this->send(0, false);
            return true;
        }
        if (f->cooldown > 0) return true;

        auto orbPos = orb->getRealPosition();
        float half = player->getObjectRect().size.height / 2.f;

        // how close are the spikes above and below the orb?
        float room = 60.f;
        auto boxes = this->boxesNear(orbPos.x);
        if (auto gap = logic::findGap(boxes, orbPos.x - 15.f, orbPos.x + 15.f, orbPos.y)) {
            room = std::max(0.f, std::min(gap->hi - orbPos.y, orbPos.y - gap->lo));
        }
        float band = logic::ufoBand(room, half, config().tightness);
        bool touching = player->getObjectRect().intersectsRect(orb->getObjectRect());

        if (logic::ufoShouldClick(pos.y, orbPos.y, dy, band, touching, player->m_isUpsideDown)) {
            // release and press in the same physics step
            this->send(0, false);
            this->send(0, true);
            f->tapRelease = true;
            f->cooldown = config().ufoDelay;
        }
        return true;
    }

    bool runWave(PlayerObject* player, CCPoint pos, float dy) {
        auto f = m_fields.self();
        float direction = player->m_isGoingLeft ? -1.f : 1.f;
        float half = player->getObjectRect().size.height / 2.f;
        auto boxes = this->boxesNear(pos.x);

        std::optional<logic::Gap> gap;
        for (float ahead : { 30.f, 15.f, 5.f }) { // shorten the view if a slanted gap looks closed
            float a = pos.x - half * direction;
            float b = pos.x + (half + ahead) * direction;
            gap = logic::findGap(boxes, std::min(a, b), std::max(a, b), pos.y);
            if (gap && gap->hi - gap->lo >= half * 2.f) break;
        }
        if (!gap) {
            f->hasCenter = false;
            return false;
        }

        float center = (gap->lo + gap->hi) / 2.f;
        float drift = f->hasCenter ? std::clamp(center - f->lastCenter, -3.f, 3.f) : 0.f;
        f->lastCenter = center;
        f->hasCenter = true;

        f->botOwns = true;
        f->assisted = true;
        int lead = config().waveLead;
        this->send(0, logic::waveShouldHold(
            pos.y, center + drift * lead, dy, lead, player->m_isUpsideDown
        ));
        return true;
    }

    void botStep() {
        auto f = m_fields.self();
        auto player = m_player1;
        if (!player || player->m_isDead) return;
        this->cacheObjects();

        auto pos = player->getPosition();
        float dy = f->hasLast ? pos.y - f->lastY : 0.f;
        f->lastY = pos.y;
        f->hasLast = true;
        if (f->cooldown > 0) f->cooldown--;

        // player 2 only needs its controls kept the right way round
        if (f->usedPlayer2 && m_player2) {
            this->send(1, f->held[1] != this->inverted(m_player2));
        }

        if (config().ufo && player->m_isBird && this->runUfo(player, pos, dy)) return;
        if (config().wave && player->m_isDart && this->runWave(player, pos, dy)) return;
        f->botOwns = false;
        f->tapRelease = false;

        bool down = f->held[0];
        if (config().clicker && (down || !config().onlyHeld)) {
            down = f->clicker.step(config().hold, config().release);
            f->assisted = true;
        }
        else f->clicker.reset();

        if (this->inverted(player)) {
            down = !down;
            f->assisted = true;
        }
        this->send(0, down);
    }

#if BOT_NEW_GD
    void processCommands(float dt, bool isHalfTick, bool isLastTick) {
        GJBaseGameLayer::processCommands(dt, isHalfTick, isLastTick);
        if (!isHalfTick && this->isPlaying()) this->botStep();
    }
#else
    void processCommands(float dt) {
        GJBaseGameLayer::processCommands(dt);
        if (this->isPlaying()) this->botStep();
    }
#endif
};

// ---------------------------------------------------------------- level events

class $modify(BotPlayLayer, PlayLayer) {
    auto bot() {
        return static_cast<BotLayer*>(static_cast<GJBaseGameLayer*>(this))->m_fields.self();
    }

    bool blockProgress() {
        return config().safe && this->bot()->assisted;
    }

    void resetLevel() {
        auto f = this->bot();
        f->resetting = true;
        PlayLayer::resetLevel();
        f->resetting = false;
        f->sent[0] = f->sent[1] = false;
        f->botOwns = f->tapRelease = f->assisted = false;
        f->hasLast = f->hasCenter = false;
        f->cooldown = 0;
        f->clicker.reset();
    }

    // Safe mode: assisted attempts are treated like test mode, so nothing is saved
    void levelComplete() {
        bool before = m_isTestMode;
        if (this->blockProgress()) m_isTestMode = true;
        PlayLayer::levelComplete();
        m_isTestMode = before;
    }

    void destroyPlayer(PlayerObject* player, GameObject* object) {
        bool before = m_isTestMode;
        if (this->blockProgress()) m_isTestMode = true;
        PlayLayer::destroyPlayer(player, object);
        m_isTestMode = before;
    }

    void showNewBest(bool newReward, int orbs, int diamonds, bool demonKey, bool noRetry, bool noTitle) {
        if (this->blockProgress()) return;
        PlayLayer::showNewBest(newReward, orbs, diamonds, demonKey, noRetry, noTitle);
    }
};

// ---------------------------------------------------------------- menu

#if BOT_NEW_GD
class BotPopup : public geode::Popup {
#else
class BotPopup : public geode::Popup<> {
#endif
    struct Number { int* value; int min, max, step; CCLabelBMFont* label; };
    std::vector<bool*> m_toggles;
    std::vector<Number> m_numbers;

    CCLabelBMFont* addLabel(char const* text, float x, float y, float scale, CCPoint anchor) {
        auto label = CCLabelBMFont::create(text, "bigFont.fnt");
        label->setScale(scale);
        label->setAnchorPoint(anchor);
        label->setPosition({ x, y });
        m_mainLayer->addChild(label);
        return label;
    }

    void addToggle(char const* text, bool* value, float y) {
        auto toggle = CCMenuItemToggler::createWithStandardSprites(
            this, menu_selector(BotPopup::onToggle), .6f
        );
        toggle->setPosition({ 30.f, y });
        toggle->setTag(static_cast<int>(m_toggles.size()));
        toggle->toggle(*value);
        m_toggles.push_back(value);
        m_buttonMenu->addChild(toggle);
        this->addLabel(text, 48.f, y, .35f, { 0.f, .5f });
    }

    void addNumber(char const* text, int* value, int min, int max, int step, float y) {
        int index = static_cast<int>(m_numbers.size());
        this->addLabel(text, 330.f, y + 13.f, .3f, { .5f, .5f });
        auto label = this->addLabel(std::to_string(*value).c_str(), 330.f, y - 4.f, .45f, { .5f, .5f });
        for (int side : { -1, 1 }) {
            auto sprite = ButtonSprite::create(side < 0 ? "-" : "+");
            sprite->setScale(.55f);
            auto button = CCMenuItemSpriteExtra::create(
                sprite, this, menu_selector(BotPopup::onNumber)
            );
            button->setPosition({ 330.f + side * 45.f, y - 4.f });
            button->setTag(side * (index + 1));
            m_buttonMenu->addChild(button);
        }
        m_numbers.push_back({ value, min, max, step, label });
    }

    void onToggle(CCObject* sender) {
        auto toggle = static_cast<CCMenuItemToggler*>(sender);
        // isToggled still has the old state while the callback runs
        *m_toggles[toggle->getTag()] = !toggle->isToggled();
        saveConfig();
    }

    void onNumber(CCObject* sender) {
        int tag = static_cast<CCNode*>(sender)->getTag();
        auto& number = m_numbers[std::abs(tag) - 1];
        int change = tag < 0 ? -number.step : number.step;
        *number.value = std::clamp(*number.value + change, number.min, number.max);
        number.label->setString(std::to_string(*number.value).c_str());
        saveConfig();
    }

    void build() {
        this->setTitle("Bot Menu");
        auto& c = config();
        this->addToggle("UFO orb follow", &c.ufo, 222.f);
        this->addToggle("Maintain gravity", &c.gravity, 189.f);
        this->addToggle("Wave gap spam", &c.wave, 156.f);
        this->addToggle("Autoclicker", &c.clicker, 123.f);
        this->addToggle("Click only while held", &c.onlyHeld, 90.f);
        this->addToggle("Safe mode", &c.safe, 57.f);

        this->addNumber("Hold frames", &c.hold, 1, 240, 1, 217.f);
        this->addNumber("Release frames", &c.release, 1, 240, 1, 176.f);
        this->addNumber("UFO tightness %", &c.tightness, 10, 100, 5, 135.f);
        this->addNumber("UFO click delay", &c.ufoDelay, 2, 60, 1, 94.f);
        this->addNumber("Wave look-ahead", &c.waveLead, 0, 20, 1, 53.f);

        this->addLabel("1 frame = 1 physics step (240 per second)", 200.f, 18.f, .28f, { .5f, .5f });
    }

#if BOT_NEW_GD
    bool init() override {
        if (!Popup::init(400.f, 270.f)) return false;
        this->build();
        return true;
    }
#else
    bool setup() override {
        this->build();
        return true;
    }
#endif

public:
    static BotPopup* create() {
        auto popup = new BotPopup();
#if BOT_NEW_GD
        if (popup->init()) {
#else
        if (popup->initAnchored(400.f, 270.f)) {
#endif
            popup->autorelease();
            return popup;
        }
        delete popup;
        return nullptr;
    }
};

class $modify(BotPauseLayer, PauseLayer) {
    void customSetup() {
        PauseLayer::customSetup();

        auto sprite = ButtonSprite::create("Bot");
        sprite->setScale(.65f);
        auto button = CCMenuItemSpriteExtra::create(
            sprite, this, menu_selector(BotPauseLayer::onBotMenu)
        );
        button->setID("bot-menu-button"_spr);

        if (auto menu = this->getChildByID("right-button-menu")) {
            menu->addChild(button);
            menu->updateLayout();
        }
        else {
            auto fallback = CCMenu::create();
            auto size = CCDirector::get()->getWinSize();
            fallback->setPosition({ size.width - 35.f, size.height / 2.f });
            fallback->addChild(button);
            this->addChild(fallback, 10);
        }
    }

    void onBotMenu(CCObject*) {
        if (auto popup = BotPopup::create()) popup->show();
    }
};
