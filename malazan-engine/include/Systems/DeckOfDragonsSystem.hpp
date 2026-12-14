#pragma once
#include "Core/Types.hpp"
#include "Core/WorldState.hpp"
#include <string>
#include <vector>
#include <iostream>
#include <random>

namespace Malazan {

class DeckOfDragonsSystem {
public:
    // 占卜抽牌：改变全城现实法则
    static const TarotCard& draw_next_card(WorldState& state) {
        auto& deck_state = state.deck;
        if (deck_state.deck.empty()) {
            deck_state.deck = DeckState::default_deck();
        }
        std::uniform_int_distribution<size_t> dist(0, deck_state.deck.size() - 1);
        deck_state.active_card = deck_state.deck[dist(deck_state.rng)];

        std::cout << "\n========================================================================\n";
        std::cout << "  【龙之塔罗发牌 (Deck of Dragons)】\n";
        std::cout << "  翻开牌面: " << deck_state.active_card.title << " [" << deck_state.active_card.patron_name << "]\n";
        std::cout << "  神谕预兆: " << deck_state.active_card.omen_description << "\n";
        std::cout << "  现实参数修正: 法术倍率 x" << deck_state.active_card.warren_power_mult
                  << " | 潜行倍率 x" << deck_state.active_card.stealth_mult
                  << " | 反噬倍率 x" << deck_state.active_card.backfire_mult << "\n";
        std::cout << "========================================================================\n\n";

        return deck_state.active_card;
    }
};

} // namespace Malazan
