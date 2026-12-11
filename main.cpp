// Frame Perfect Assist v2
//
// Instead of faking clicks, this mod makes orb hitboxes slightly bigger.
// A click that is a few ticks early or late still lands inside the orb,
// and the game itself handles it with its normal input and hold logic.
//
// It also adds optional "coyote time": cube, ball, robot and spider can
// still jump for a few ticks after walking off a block.

#include <Geode/Geode.hpp>
#include <Geode/modify/GJBaseGameLayer.hpp>

#include <algorithm>
#include <array>

using namespace geode::prelude;

namespace {
    constexpr int JUMP_BUTTON = 1;

    // Distance the player moves in one physics tick (1/240 s) at 1x speed.
    // 1x speed is about 311.6 units per second.
    constexpr float UNITS_PER_TICK_1X = 311.58f / 240.0f;

    bool settingOn(char const* key) {
        return Mod::get()->getSettingValue<bool>(key);
    }

    int64_t intensityTicks() {
        if (!settingOn("enabled")) return 0;
        return std::clamp<int64_t>(Mod::get()->getSettingValue<int64_t>("intensity"), 0, 20);
    }

    // Game modes that can only jump while on the ground.
    bool needsGround(PlayerObject* p) {
        return !(p->m_isShip || p->m_isBird || p->m_isDart || p->m_isSwing);
    }

    bool isFalling(PlayerObject* p) {
        return p->m_isUpsideDown ? p->m_yVelocity >= 0.0 : p->m_yVelocity <= 0.0;
    }
}

class $modify(FPAssistLayer, GJBaseGameLayer) {
    struct Fields {
        bool orbsExpanded = false;
        double time = 0.0;
        std::array<double, 2> lastGroundTime{ -1e9, -1e9 };
        std::array<bool, 2> usedCoyote{ false, false };
    };

    bool assistActive() {
        auto pl = PlayLayer::get();
        return pl && static_cast<GJBaseGameLayer*>(pl) == this;
    }

    PlayerObject* playerAt(int i) {
        return i == 0 ? m_player1 : m_player2;
    }

    bool playerActive(int i) {
        auto p = playerAt(i);
        if (!p || p->m_isDead) return false;
        if (i == 1 && !p->isVisible()) return false;
        return true;
    }

    bool affectsPlayer(int i, bool isPlayer1) {
        bool twoPlayer = m_levelSettings && m_levelSettings->m_twoPlayerMode;
        if (!twoPlayer) return true;
        return (i == 0) == isPlayer1;
    }

    // Grow every orb's hitbox once, when the level starts.
    void expandOrbs() {
        auto f = m_fields.self();
        if (f->orbsExpanded || !m_objects) return;
        f->orbsExpanded = true;

        if (!settingOn("bigger-orbs")) return;
        auto ticks = intensityTicks();
        if (ticks <= 0) return;

        // Extra size on each side = how far you travel in N ticks.
        float extra = UNITS_PER_TICK_1X * static_cast<float>(ticks);

        int count = 0;
        for (auto obj : CCArrayExt<GameObject*>(m_objects)) {
            auto ring = typeinfo_cast<RingObject*>(obj);
            if (!ring) continue;
            ring->m_width += extra * 2.0f;
            ring->m_height += extra * 2.0f;
            ring->dirtifyObjectRect();
            ring->m_isOrientedBoxDirty = true;
            count++;
        }
        log::info("Frame Perfect Assist: enlarged {} orbs by {} units per side", count, extra);
    }

    void handleButton(bool down, int button, bool isPlayer1) {
        if (!down || button != JUMP_BUTTON || !assistActive()
            || !settingOn("coyote-jump") || intensityTicks() <= 0) {
            GJBaseGameLayer::handleButton(down, button, isPlayer1);
            return;
        }

        auto f = m_fields.self();
        double win = static_cast<double>(intensityTicks()) / 240.0;
        std::array<bool, 2> coyote{};

        for (int i = 0; i < 2; i++) {
            if (!playerActive(i) || !affectsPlayer(i, isPlayer1)) continue;
            auto p = playerAt(i);
            if (p->m_isOnGround || !needsGround(p)) continue;

            // Don't fire if you're touching an orb: let the orb take the click.
            if (p->m_touchingRings && p->m_touchingRings->count() > 0) continue;

            double since = f->time - f->lastGroundTime[i];
            if (!f->usedCoyote[i] && since > 0.0 && since <= win && isFalling(p)) {
                coyote[i] = true;
                f->usedCoyote[i] = true;
            }
        }

        for (int i = 0; i < 2; i++) {
            if (coyote[i]) playerAt(i)->m_isOnGround = true;
        }

        GJBaseGameLayer::handleButton(down, button, isPlayer1);
    }

    void update(float dt) {
        if (assistActive()) expandOrbs();

        GJBaseGameLayer::update(dt);
        if (!assistActive()) return;

        auto f = m_fields.self();
        f->time += dt;

        for (int i = 0; i < 2; i++) {
            if (!playerActive(i)) continue;
            if (playerAt(i)->m_isOnGround) {
                f->lastGroundTime[i] = f->time;
                f->usedCoyote[i] = false;
            }
        }
    }
};
