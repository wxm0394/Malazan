#pragma once
#include "Core/ECS.hpp"
#include "Core/Types.hpp"
#include "Core/WorldState.hpp"
#include "Components/Components.hpp"
#include "Components/BossComponent.hpp"
#include "Components/DragnipurComponent.hpp"
#include "Components/FactionReputationComponent.hpp"
#include "World/DarujhistanMap.hpp"

#include <algorithm>
#include <string>
#include <vector>

namespace Malazan {

// ============================================================================
// 《月之花园》多视角群像叙事、原著事件链编年史与 4 大分支结局系统 (Phase 8)
// ============================================================================
class NarrativeSystem {
public:
    static std::string pov_name(NarrativePov pov) {
        switch (pov) {
            case NarrativePov::Kalam_Bridgeburners: return "卡拉姆·梅哈尔 [焚桥者]";
            case NarrativePov::Paran_AdjunctTrail:  return "加诺斯·帕兰 [副官线索]";
            case NarrativePov::Crokus_PhoenixInn:   return "克罗库斯·幼手 [凤凰客栈]";
            case NarrativePov::Rake_MoonsSpawn:     return "阿诺曼德·雷克 [漂浮城]";
        }
        return "未知视角";
    }

    static std::string pov_short_label(NarrativePov pov) {
        switch (pov) {
            case NarrativePov::Kalam_Bridgeburners: return "卡拉姆";
            case NarrativePov::Paran_AdjunctTrail:  return "帕兰";
            case NarrativePov::Crokus_PhoenixInn:   return "克罗库斯";
            case NarrativePov::Rake_MoonsSpawn:     return "雷克";
        }
        return "未知";
    }

    static std::string pov_tactical_insight(NarrativePov pov) {
        switch (pov) {
            case NarrativePov::Kalam_Bridgeburners:
                return "视角专长：屋顶暗杀与莫兰斯工兵布雷，洞察帝国爪牙渗透路线。";
            case NarrativePov::Paran_AdjunctTrail:
                return "视角专长：追踪副官洛恩与精力果地脉，揭示雷斯特护甲弱点与阿扎斯共鸣。";
            case NarrativePov::Crokus_PhoenixInn:
                return "视角专长：凤凰客栈情报网与奥彭硬币运势，串联克鲁普大梦与刺客公会。";
            case NarrativePov::Rake_MoonsSpawn:
                return "视角专长：黑剑德拉格尼普尔与纯暗沃伦威压，可于暴君虚弱时降下黑剑斩杀。";
        }
        return "";
    }

    static NarrativePov cycle_pov(WorldState& state, std::vector<std::string>& out_logs) {
        uint8_t next = static_cast<uint8_t>((static_cast<int>(state.narrative.active_pov) + 1) % 4);
        state.narrative.active_pov = static_cast<NarrativePov>(next);
        out_logs.push_back("【群像视角切换】当前视角 -> " + pov_name(state.narrative.active_pov));
        out_logs.push_back("  " + pov_tactical_insight(state.narrative.active_pov));
        return state.narrative.active_pov;
    }

    // 记录一条多视角原著编年史（按标题去重）
    static bool record_event(
        WorldState& state,
        NarrativePov pov,
        const std::string& title,
        const std::string& text,
        std::vector<std::string>& out_logs
    ) {
        for (const auto& entry : state.narrative.chronicle) {
            if (entry.title == title) return false;
        }
        state.narrative.chronicle.push_back(ChronicleEntry{
            .tick = state.turn.global_tick_count,
            .pov = pov,
            .title = title,
            .text = text
        });
        out_logs.push_back("【群像编年史·" + pov_short_label(pov) + "】《" + title + "》");
        out_logs.push_back("  " + text);
        return true;
    }

    // 开局注入《月之花园》多视角序章事件链
    static void seed_opening_chronicle(WorldState& state, std::vector<std::string>& out_logs) {
        record_event(
            state,
            NarrativePov::Kalam_Bridgeburners,
            "焚桥者潜入蓝火之城",
            "卡拉姆与快班受威士忌杰克密令潜入达鲁基斯坦：表面执行帝国布雷渗透，实则查明女皇拉辛清洗焚桥者的真正意图。",
            out_logs
        );
        record_event(
            state,
            NarrativePov::Crokus_PhoenixInn,
            "凤凰客栈与双子硬币",
            "仲夏夜狂欢节前夕，飞贼克罗库斯在青石屋檐拾起奥彭硬币；克鲁普与巴鲁克已在暗中察觉帝国爪牙与漂浮城的逼近。",
            out_logs
        );
    }

    // 主线剧幕推进时触发原著群像幕间插曲
    static void on_act_transition(StoryAct new_act, WorldState& state, std::vector<std::string>& out_logs) {
        if (new_act == StoryAct::Act2_TyrantAwakening) {
            state.narrative.lorn_finnest_planted = true;
            record_event(
                state,
                NarrativePov::Paran_AdjunctTrail,
                "加德罗比丘陵·副官洛恩破封",
                "加诺斯·帕兰目睹帝国副官洛恩以奥塔拉尔剑解除古冢封印：雷斯特本体苏醒南下，而洛恩已将精力果(Finnest)悄然埋入达鲁基斯坦城内花园。",
                out_logs
            );
            record_event(
                state,
                NarrativePov::Rake_MoonsSpawn,
                "漂浮城降临·五龙盘旋蓝湖",
                "阿诺曼德·雷克立于漂浮城黑曜石尖塔，感受 Omtose Phellack 严霜逼近；提斯特·安迪龙裔腾空列阵，德拉格尼普尔发出低沉车轮轰鸣。",
                out_logs
            );
        } else if (new_act == StoryAct::Act3_AzathConvergence) {
            record_event(
                state,
                NarrativePov::Crokus_PhoenixInn,
                "精力果橡树·阿扎斯地脉觉醒",
                "克鲁普在大梦中微笑颔首：失去坚冰护甲的雷斯特被自己昔日的精力果橡树死死吸引，沉睡的阿扎斯之屋正准备吞噬这位上古暴君。",
                out_logs
            );
        }
    }

    // 评估当前玩家选择与世界态对应的 4 大分支结局
    static EndingId evaluate_ending(
        Registry& reg,
        const WorldState& state,
        Entity player,
        bool slain_by_dragnipur = false
    ) {
        if (slain_by_dragnipur) {
            return EndingId::Dragnipur_DragonConvergence;
        }

        int phoenix_rep = 0;
        int guild_rep = 0;
        if (player != NULL_ENTITY && reg.has<FactionReputationComponent>(player)) {
            const auto& rep = reg.get<FactionReputationComponent>(player);
            phoenix_rep = rep.get(Faction::PhoenixInnCircle);
            guild_rep = rep.get(Faction::CityAssassinsGuild);
        }

        // 1. 混沌焦土结局：阿扎斯警觉极高或留有活跃裂隙，且未削弱精力果就强行收束
        bool high_chaos = (state.warren.azath_house_alertness >= 80.0f) ||
                          (!state.rifts.active_rifts.empty() && !state.quests.raest_finnest_weakened);
        if (high_chaos) {
            return EndingId::Chaos_PyrrhicWinter;
        }

        // 2. 正史结局：削弱精力果或达成雷克/克鲁普正史联盟，且未倒向刺客公会独大
        bool canon_alignment = (state.quests.raest_finnest_weakened &&
                                (state.narrative.rake_pact_sealed || state.narrative.kruppe_dream_council)) ||
                               (phoenix_rep >= 20 && !state.narrative.vorcan_guild_truce);
        if (canon_alignment) {
            return EndingId::Canon_AzathHouseDawn;
        }

        // 3. 暗影公会掌权结局：与沃尔坎达成刺客公会同盟且公会声望主导
        if (state.narrative.vorcan_guild_truce || guild_rep >= 20) {
            return EndingId::Shadow_GuildAscendancy;
        }

        // 默认保底回到正史阿扎斯破晓
        return EndingId::Canon_AzathHouseDawn;
    }

    // 替代终局路径：若与雷克立约且雷斯特坚冰护甲已破，可呼唤雷克挥动德拉格尼普尔斩杀暴君
    static bool trigger_dragnipur_execution(
        Registry& reg,
        WorldState& state,
        Entity player,
        std::vector<std::string>& out_logs
    ) {
        auto& st = state.storyline;
        if (st.current_act != StoryAct::Act2_TyrantAwakening && st.current_act != StoryAct::Act3_AzathConvergence) {
            return false;
        }
        if (!state.narrative.rake_pact_sealed) {
            out_logs.push_back("【黑剑未应】尚未与阿诺曼德·雷克立约，漂浮城暂不直接介入斩杀。");
            return false;
        }
        if (st.boss_raest_entity == NULL_ENTITY || !reg.has<ActorComponent>(st.boss_raest_entity) ||
            !reg.has<JaghutTyrantComponent>(st.boss_raest_entity)) {
            return false;
        }

        auto& boss_act = reg.get<ActorComponent>(st.boss_raest_entity);
        auto& boss_jt = reg.get<JaghutTyrantComponent>(st.boss_raest_entity);
        if (!boss_act.is_alive) return false;
        if (boss_jt.frost_armor > 0 && boss_act.hp * 2 > boss_act.max_hp) {
            out_logs.push_back("【黑剑时机未至】需先击碎雷斯特坚冰护甲或将其血量压低至 50% 以下！");
            return false;
        }

        boss_act.hp = 0;
        boss_act.is_alive = false;
        for (auto [ent, drag] : reg.view<DragnipurComponent>()) {
            (void)ent;
            drag.trapped_souls.push_back(TrappedSoul{.name = "贾格特暴君·雷斯特 (Raest)", .former_faction = Faction::JaghutTyrantRaest, .combat_power = 999, .pull_effort = 18.0f});
            break;
        }

        st.current_act = StoryAct::Victory;
        state.narrative.unlocked_ending = evaluate_ending(reg, state, player, true);
        state.narrative.epilogue_modal_pending = true;
        state.audio.current_bgm = BgmTrack::DarujhistanNight;
        state.audio.emit_sfx(SfxEvent::QuestComplete);

        record_event(
            state,
            NarrativePov::Rake_MoonsSpawn,
            "黑剑斩暴君·大车锁太古",
            "黑翼巨龙自蓝湖夜空俯冲，阿诺曼德·雷克化回人形挥落德拉格尼普尔！雷斯特在惊骇中被斩入无尽黑暗大车，阿扎斯之屋尚未破土便重归沉寂。",
            out_logs
        );
        out_logs.push_back("*************************************************");
        out_logs.push_back("【分歧终局达成】" + get_ending_title(state.narrative.unlocked_ending));
        out_logs.push_back("*************************************************");
        return true;
    }

    static std::string get_ending_title(EndingId id) {
        switch (id) {
            case EndingId::Canon_AzathHouseDawn:
                return "【正史结局】阿扎斯破土 · 蓝火之城的破晓";
            case EndingId::Dragnipur_DragonConvergence:
                return "【分歧结局】黑剑龙影 · 漂浮城庇护纪元";
            case EndingId::Shadow_GuildAscendancy:
                return "【分歧结局】暗影契约 · 刺客公会与焚桥者共治";
            case EndingId::Chaos_PyrrhicWinter:
                return "【分歧结局】混沌严霜 · 蓝火焦土的流亡";
            case EndingId::None:
                return "尚未达成终局";
        }
        return "";
    }

    static std::vector<std::string> get_ending_epilogue(EndingId id) {
        switch (id) {
            case EndingId::Canon_AzathHouseDawn:
                return {
                    "【卡拉姆 & 快班】焚桥者彻底看清女皇的背叛，决意脱离帝国，转而与杜杰克暗中联手。",
                    "【帕兰】副官洛恩死于暗巷反噬；帕兰见证精力果橡树化为阿扎斯之屋，锁住了雷斯特。",
                    "【克罗库斯 & 克鲁普】奥彭硬币归于沉寂，克罗库斯告别凤凰客栈，护送阿普萨拉启程。",
                    "【雷克】漂浮城高悬蓝湖之上，达鲁基斯坦保住了自由城邦的独立与仲夏夜蓝火。"
                };
            case EndingId::Dragnipur_DragonConvergence:
                return {
                    "【雷克】德拉格尼普尔吞噬了上古暴君雷斯特，黑剑大车多了一位足以撼动混沌的拉车苦役。",
                    "【马兰赞帝国】帝国远征军在漂浮城绝对武力前止步，达鲁基斯坦议会转向提斯特·安迪立约。",
                    "【卡拉姆 & 帕兰】阿扎斯之屋未曾破土，但黑夜之子的阴影自此长久笼罩蓝火之城。"
                };
            case EndingId::Shadow_GuildAscendancy:
                return {
                    "【沃尔坎 & 刺客公会】借焚桥者肃清帝国爪牙之机，刺客公会一举收编达鲁基斯坦地下网络。",
                    "【卡拉姆 & 快班】焚桥者获得公会庇护与无限莫兰斯军火补给，成为自由城暗夜真正的执刀者。",
                    "【凤凰客栈】议会腐败派系在暗夜清洗中瓦解，蓝火之城进入暗影秩序主导的新时代。"
                };
            case EndingId::Chaos_PyrrhicWinter:
                return {
                    "【惨胜代价】高企的混沌裂隙与未削弱的精力果引发地脉撕裂，半座城区沦为蓝火焦土。",
                    "【阿扎斯之屋】苍白古木虽吞下了雷斯特，却也将大片街区永久化作扭曲的禁地花园。",
                    "【焚桥者】卡拉姆与快班掩护幸存者撤入古墓暗道，在严霜余烬中踏上漫长的流亡之路。"
                };
            case EndingId::None:
                return {"主线仍在推进中。探索三大区块、与群像角色立约并终结暴君雷斯特以解锁终局。"};
        }
        return {};
    }
};

} // namespace Malazan
