#pragma once
#include "Core/Types.hpp"
#include <string>
#include <vector>
#include <memory>
#include <cstdint>

namespace Malazan {

enum class ItemCategory : uint8_t {
    Weapon,
    Armor,
    Munition,
    Consumable,
    Relic,
    CraftingMaterial
};

enum class ItemRarity : uint8_t {
    Common,          // 普通铁器/布甲
    MoranthCraft,    // 莫兰斯炼金术造物（炼金火药、轻甲黑壳）
    WarrenInfused,   // 沃伦附魔器物
    OtataralForged,  // 奥塔拉尔反魔矿石锻造（赭红锈刃，撕裂法网）
    ElderArtifact    // 太古神器（提斯·安迪尔族暗夜之刃、龙之塔罗法器等）
};

enum class ItemAffix : uint8_t {
    None = 0,
    OtataralTempered,  // 奥塔拉尔淬炼（反魔力场 + 额外劈斩伤害）
    ShadowVeiled,      // 暗影帷幕（潜行与暴击加成）
    MoranthReinforced, // 莫兰斯甲壳加固（高护甲与生命上限加成）
    WarrenConductive,  // 沃伦导流（法术威能与暴击加成）
    JaghutFrostbitten, // 贾格特严霜（冰霜威能与重甲穿透）
    TisteNightforged   // 提斯暗夜锻造（高伤害、高暴击与潜行）
};

inline std::string item_rarity_to_string(ItemRarity r) {
    switch (r) {
        case ItemRarity::Common:         return "普通";
        case ItemRarity::MoranthCraft:   return "莫兰斯精工";
        case ItemRarity::WarrenInfused:  return "沃伦附魔";
        case ItemRarity::OtataralForged: return "奥塔拉尔锻造";
        case ItemRarity::ElderArtifact:  return "太古神器";
        default:                         return "未知";
    }
}

inline std::string item_affix_to_string(ItemAffix a) {
    switch (a) {
        case ItemAffix::None:              return "无词条";
        case ItemAffix::OtataralTempered:  return "奥塔拉尔淬炼";
        case ItemAffix::ShadowVeiled:      return "暗影帷幕";
        case ItemAffix::MoranthReinforced: return "莫兰斯加固";
        case ItemAffix::WarrenConductive:  return "沃伦导流";
        case ItemAffix::JaghutFrostbitten: return "贾格特严霜";
        case ItemAffix::TisteNightforged:  return "提斯暗夜锻造";
        default:                           return "未知词条";
    }
}

struct Item {
    std::string id{"unknown_item"};
    std::string name{"无名道具"};
    std::string description{""};
    ItemCategory category{ItemCategory::Consumable};
    ItemRarity rarity{ItemRarity::Common};

    int32_t damage{0};
    DamageType damage_type{DamageType::PhysicalSlash};
    int32_t armor_bonus{0};

    // 奥塔拉尔反魔特性
    bool has_otataral{false};
    float otataral_radius{3.0f};

    // 莫兰斯炸药特性
    bool is_munition{false};
    MoranthMunitionType munition_type{MoranthMunitionType::Sharper};

    // 恢复与辅助特性
    int32_t heal_amount{0};
    int32_t charges{1};
    int32_t max_charges{1};

    // Phase 10: 装备词条与进阶战斗属性
    ItemAffix affix{ItemAffix::None};
    int32_t crit_chance_pct{0};
    int32_t stealth_bonus{0};
    int32_t max_hp_bonus{0};
    float warren_power_bonus{0.0f};

    [[nodiscard]] bool is_usable() const {
        return (category == ItemCategory::Consumable || category == ItemCategory::Munition) && charges > 0;
    }
};

class ItemFactory {
public:
    static Item create_otataral_dagger() {
        return Item{
            .id = "otataral_long_dagger",
            .name = "奥塔拉尔长匕首 (Otataral Long Dagger)",
            .description = "卡拉姆贴身死决短兵。刃身由纯粹的生锈赭红奥塔拉尔反魔矿石捶打而成，天然散发能熄灭一切沃伦法门通道的绝死力场。",
            .category = ItemCategory::Weapon,
            .rarity = ItemRarity::OtataralForged,
            .damage = 42,
            .damage_type = DamageType::PhysicalSlash,
            .armor_bonus = 0,
            .has_otataral = true,
            .otataral_radius = 3.5f,
            .is_munition = false,
            .heal_amount = 0,
            .charges = 1,
            .max_charges = 1,
            .affix = ItemAffix::OtataralTempered,
            .crit_chance_pct = 12,
            .stealth_bonus = 10
        };
    }

    static Item create_bridgeburner_blade() {
        return Item{
            .id = "bridgeburner_blade",
            .name = "破桥军战壕军刀 (Bridgeburner Trench Blade)",
            .description = "玛拉赞帝国第九军团标准配发合金宽刃刀，兼具肉搏劈砍与格挡能力，伴随第七纵队浴血数载。",
            .category = ItemCategory::Weapon,
            .rarity = ItemRarity::Common,
            .damage = 28,
            .damage_type = DamageType::PhysicalSlash,
            .armor_bonus = 4,
            .has_otataral = false,
            .otataral_radius = 0.0f,
            .is_munition = false,
            .heal_amount = 0,
            .charges = 1,
            .max_charges = 1
        };
    }

    static Item create_moranth_burner() {
        return Item{
            .id = "moranth_burner",
            .name = "莫兰斯燃烧弹 (Moranth Burner)",
            .description = "莫兰斯黑甲同盟研制的强效炼金火剂，掷出后剧烈灼烧周围地面，可瞬间引爆泄漏的达鲁基斯坦蓝火煤气管网。",
            .category = ItemCategory::Munition,
            .rarity = ItemRarity::MoranthCraft,
            .damage = 60,
            .damage_type = DamageType::MoranthExplosive,
            .armor_bonus = 0,
            .has_otataral = false,
            .otataral_radius = 0.0f,
            .is_munition = true,
            .munition_type = MoranthMunitionType::Burner,
            .heal_amount = 0,
            .charges = 3,
            .max_charges = 3
        };
    }

    static Item create_moranth_sharper() {
        return Item{
            .id = "moranth_sharper",
            .name = "莫兰斯破片弹 (Moranth Sharper)",
            .description = "高爆破片陶罐炸弹。爆炸瞬间喷射数以千计的锋利陶片，粉碎木质屋顶结构并撕裂周围所有无重甲护体目标。",
            .category = ItemCategory::Munition,
            .rarity = ItemRarity::MoranthCraft,
            .damage = 75,
            .damage_type = DamageType::MoranthExplosive,
            .armor_bonus = 0,
            .has_otataral = false,
            .otataral_radius = 0.0f,
            .is_munition = true,
            .munition_type = MoranthMunitionType::Sharper,
            .heal_amount = 0,
            .charges = 2,
            .max_charges = 2
        };
    }

    static Item create_moranth_cusser() {
        return Item{
            .id = "moranth_cusser",
            .name = "莫兰斯“卡瑟”重爆弹 (Moranth Cusser)",
            .description = "破桥军最恐惧亦最依赖的毁灭之球。装药量足以将一整座石造多层要塞直接轰平为瓦砾废墟，震慑上古首领级神魔。",
            .category = ItemCategory::Munition,
            .rarity = ItemRarity::MoranthCraft,
            .damage = 180,
            .damage_type = DamageType::MoranthExplosive,
            .armor_bonus = 0,
            .has_otataral = false,
            .otataral_radius = 0.0f,
            .is_munition = true,
            .munition_type = MoranthMunitionType::Sharper,
            .heal_amount = 0,
            .charges = 1,
            .max_charges = 1
        };
    }

    static Item create_denul_draught() {
        return Item{
            .id = "denul_draught",
            .name = "德努尔愈合合剂 (Denul Draught)",
            .description = "萃取自德努尔（Denul）治愈沃伦活性能量的金色药剂，快速愈合内外贯穿创伤，止血生肌。",
            .category = ItemCategory::Consumable,
            .rarity = ItemRarity::WarrenInfused,
            .damage = 0,
            .damage_type = DamageType::PhysicalSlash,
            .armor_bonus = 0,
            .has_otataral = false,
            .otataral_radius = 0.0f,
            .is_munition = false,
            .heal_amount = 45,
            .charges = 2,
            .max_charges = 2
        };
    }

    static Item create_tlan_flint_sword() {
        return Item{
            .id = "tlan_flint_sword",
            .name = "提兰·伊玛斯古燧石战刃 (T'lan Imass Flint Blade)",
            .description = "三十万年前太古骨骼仪式打磨的燧石大剑，天然散发提兰（Tellann）荒火的纯净不朽微芒，永不生锈与卷刃。",
            .category = ItemCategory::Weapon,
            .rarity = ItemRarity::ElderArtifact,
            .damage = 48,
            .damage_type = DamageType::PhysicalSlash,
            .armor_bonus = 6,
            .has_otataral = false,
            .otataral_radius = 0.0f,
            .is_munition = false,
            .heal_amount = 0,
            .charges = 1,
            .max_charges = 1,
            .affix = ItemAffix::WarrenConductive,
            .crit_chance_pct = 15,
            .warren_power_bonus = 0.20f
        };
    }

    static Item create_finnest_acorn() {
        return Item{
            .id = "finnest_relic",
            .name = "雷斯特的芬尼斯古橡果 (Raest's Finnest Acorn)",
            .description = "上古贾格特暴君将自身近半太古魔能封存剥离所凝聚的活体容器。佩戴时魔力激荡，但亦会招致阿扎斯之木的本能索求。",
            .category = ItemCategory::Relic,
            .rarity = ItemRarity::ElderArtifact,
            .damage = 0,
            .damage_type = DamageType::ChaosDisruption,
            .armor_bonus = 15,
            .has_otataral = false,
            .otataral_radius = 0.0f,
            .is_munition = false,
            .heal_amount = 0,
            .charges = 1,
            .max_charges = 1,
            .affix = ItemAffix::JaghutFrostbitten,
            .warren_power_bonus = 0.30f
        };
    }

    // Phase 10 新增原著装备与词条圣物
    static Item create_claw_shadow_stiletto() {
        return Item{
            .id = "claw_shadow_stiletto",
            .name = "帝国爪牙暗影短剑 (Claw Shadow Stiletto)",
            .description = "帝国爪牙暗杀部队制式暗刃，剑身经暗影沃伦浸染，极擅屋顶突袭与要害穿刺。",
            .category = ItemCategory::Weapon,
            .rarity = ItemRarity::WarrenInfused,
            .damage = 34,
            .damage_type = DamageType::PhysicalSlash,
            .armor_bonus = 2,
            .charges = 1,
            .max_charges = 1,
            .affix = ItemAffix::ShadowVeiled,
            .crit_chance_pct = 18,
            .stealth_bonus = 20
        };
    }

    static Item create_adjunct_otataral_sword() {
        return Item{
            .id = "adjunct_otataral_sword",
            .name = "副官洛恩的奥塔拉尔宽剑 (Adjunct's Otataral Broadsword)",
            .description = "帝国副官洛恩随身佩剑。整柄剑刃以高纯度奥塔拉尔矿铸就，所过之处一切沃伦法术尽数寂灭。",
            .category = ItemCategory::Weapon,
            .rarity = ItemRarity::OtataralForged,
            .damage = 54,
            .damage_type = DamageType::PhysicalSlash,
            .armor_bonus = 6,
            .has_otataral = true,
            .otataral_radius = 4.0f,
            .charges = 1,
            .max_charges = 1,
            .affix = ItemAffix::OtataralTempered,
            .crit_chance_pct = 15
        };
    }

    static Item create_moranth_carapace_vest() {
        return Item{
            .id = "moranth_carapace_vest",
            .name = "黑莫兰斯几丁质轻甲 (Black Moranth Carapace)",
            .description = "由黑莫兰斯工匠以巨虫甲壳层压打造的战甲，轻盈耐爆，可有效缓冲莫兰斯破片与冷兵器劈砍。",
            .category = ItemCategory::Armor,
            .rarity = ItemRarity::MoranthCraft,
            .damage = 0,
            .damage_type = DamageType::PhysicalSlash,
            .armor_bonus = 18,
            .charges = 1,
            .max_charges = 1,
            .affix = ItemAffix::MoranthReinforced,
            .max_hp_bonus = 20
        };
    }

    static Item create_guild_night_cloak() {
        return Item{
            .id = "guild_night_cloak",
            .name = "沃尔坎刺客公会夜行斗篷 (Vorcan's Guild Cloak)",
            .description = "达鲁基斯坦刺客公会高阶成员专属斗篷，在蓝火街灯与屋瓦暗影中几乎完全隐形。",
            .category = ItemCategory::Armor,
            .rarity = ItemRarity::WarrenInfused,
            .damage = 0,
            .damage_type = DamageType::PhysicalSlash,
            .armor_bonus = 11,
            .charges = 1,
            .max_charges = 1,
            .affix = ItemAffix::ShadowVeiled,
            .crit_chance_pct = 15,
            .stealth_bonus = 30
        };
    }

    static Item create_jaghut_frost_amulet() {
        return Item{
            .id = "jaghut_frost_amulet",
            .name = "太古贾格特冰霜护符 (Jaghut Omtose Amulet)",
            .description = "残留着奥姆托斯·费拉克寒冰沃伦气息的古骨护符，显著增强护甲与法术威能。",
            .category = ItemCategory::Relic,
            .rarity = ItemRarity::ElderArtifact,
            .damage = 0,
            .damage_type = DamageType::WarrenFire,
            .armor_bonus = 12,
            .charges = 1,
            .max_charges = 1,
            .affix = ItemAffix::JaghutFrostbitten,
            .crit_chance_pct = 10,
            .max_hp_bonus = 15,
            .warren_power_bonus = 0.35f
        };
    }

    static Item create_hound_shadow_fang() {
        return Item{
            .id = "hound_shadow_fang",
            .name = "暗影猎犬·基尔獠牙匕 (Hound of Shadow Fang)",
            .description = "自暗影王座猎犬折断的獠牙打磨而成，萦绕着拉尚与暗夜的寒意，暴击致命。",
            .category = ItemCategory::Weapon,
            .rarity = ItemRarity::ElderArtifact,
            .damage = 46,
            .damage_type = DamageType::PhysicalSlash,
            .armor_bonus = 2,
            .charges = 1,
            .max_charges = 1,
            .affix = ItemAffix::TisteNightforged,
            .crit_chance_pct = 25,
            .stealth_bonus = 20
        };
    }

    static Item create_sulfur_crystal(int32_t count = 1) {
        return Item{
            .id = "sulfur_crystal",
            .name = "炼金天然硫磺结晶 (Sulfur Crystal)",
            .description = "莫兰斯黑火药提纯核心组分，遇火剧烈释放氧化膨胀能量。",
            .category = ItemCategory::CraftingMaterial,
            .rarity = ItemRarity::Common,
            .charges = count,
            .max_charges = 99
        };
    }

    static Item create_blue_fire_residue(int32_t count = 1) {
        return Item{
            .id = "blue_fire_residue",
            .name = "达鲁基斯坦蓝火残渣 (Blue Fire Residue)",
            .description = "地底高压煤气冷凝萃取物，极度易挥发并带有高热沃伦催化反应。",
            .category = ItemCategory::CraftingMaterial,
            .rarity = ItemRarity::MoranthCraft,
            .charges = count,
            .max_charges = 99
        };
    }

    static Item create_moranth_chitin_casing(int32_t count = 1) {
        return Item{
            .id = "moranth_chitin_casing",
            .name = "莫兰斯几丁质外壳 (Moranth Chitin Casing)",
            .description = "黑莫兰斯军械独有的耐压虫壳，能在高压下封闭炸药能量直至引信触发。",
            .category = ItemCategory::CraftingMaterial,
            .rarity = ItemRarity::MoranthCraft,
            .charges = count,
            .max_charges = 99
        };
    }

    static Item create_quick_alchemical_fuse(int32_t count = 1) {
        return Item{
            .id = "alchemical_fuse",
            .name = "炼金速燃引信 (Quick Fuse)",
            .description = "浸泡过特拉斯（Telas）微量火油的精准延时引信。",
            .category = ItemCategory::CraftingMaterial,
            .rarity = ItemRarity::Common,
            .charges = count,
            .max_charges = 99
        };
    }

    static Item create_moranth_directional_mine(int32_t count = 1) {
        return Item{
            .id = "moranth_directional_mine",
            .name = "破桥军莫兰斯定向地雷 (Sapper Directional Mine)",
            .description = "工兵费德勒与赫奇联合研制，布设在街面或屋顶，敌方踏入扇面立即引发毁灭性破片与冲击波。",
            .category = ItemCategory::Munition,
            .rarity = ItemRarity::MoranthCraft,
            .damage = 125,
            .damage_type = DamageType::MoranthExplosive,
            .is_munition = true,
            .munition_type = MoranthMunitionType::DirectionalMine,
            .charges = count,
            .max_charges = 10
        };
    }

    static Item create_by_id(const std::string& id, int32_t charges = -1) {
        Item item;
        if (id == "otataral_long_dagger") item = create_otataral_dagger();
        else if (id == "bridgeburner_blade") item = create_bridgeburner_blade();
        else if (id == "moranth_burner") item = create_moranth_burner();
        else if (id == "moranth_sharper") item = create_moranth_sharper();
        else if (id == "moranth_cusser") item = create_moranth_cusser();
        else if (id == "denul_draught") item = create_denul_draught();
        else if (id == "tlan_flint_sword") item = create_tlan_flint_sword();
        else if (id == "finnest_relic") item = create_finnest_acorn();
        else if (id == "claw_shadow_stiletto") item = create_claw_shadow_stiletto();
        else if (id == "adjunct_otataral_sword") item = create_adjunct_otataral_sword();
        else if (id == "moranth_carapace_vest") item = create_moranth_carapace_vest();
        else if (id == "guild_night_cloak") item = create_guild_night_cloak();
        else if (id == "jaghut_frost_amulet") item = create_jaghut_frost_amulet();
        else if (id == "hound_shadow_fang") item = create_hound_shadow_fang();
        else if (id == "sulfur_crystal") item = create_sulfur_crystal(charges > 0 ? charges : 1);
        else if (id == "blue_fire_residue") item = create_blue_fire_residue(charges > 0 ? charges : 1);
        else if (id == "moranth_chitin_casing") item = create_moranth_chitin_casing(charges > 0 ? charges : 1);
        else if (id == "alchemical_fuse") item = create_quick_alchemical_fuse(charges > 0 ? charges : 1);
        else if (id == "moranth_directional_mine") item = create_moranth_directional_mine(charges > 0 ? charges : 1);
        else {
            item.id = id;
            item.name = id;
        }
        if (charges > 0) {
            item.charges = charges;
        }
        return item;
    }
};

} // namespace Malazan
