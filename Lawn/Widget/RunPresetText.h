#pragma once
#include "../Run/RunRules.h"

namespace RunPresetText {
inline const char* Name(int tier) {
    switch(tier) {
    case RunRules::CASUAL: return ModText::Tr("休闲","Casual");
    case RunRules::EASY: return ModText::Tr("轻松","Easy");
    case RunRules::HIGH: return ModText::Tr("高压","High");
    case RunRules::NIGHTMARE: return ModText::Tr("噩梦","Nightmare");
    default: return ModText::Tr("标准","Standard");
    }
}
inline const char* Hint(int tier, bool endless) {
    switch(tier) {
    case RunRules::CASUAL: return ModText::Tr("60 秒准备 · 半量慢波 · 无僵尸强化","60s / Half waves / No boosts");
    case RunRules::EASY: return ModText::Tr("30 秒准备 · 慢波 · 无僵尸强化","30s / Slow waves / No boosts");
    case RunRules::HIGH: return endless ? ModText::Tr("30 秒准备 · 第 6 关起混入植物僵尸","30s / ZomBotany from level 6") :
        ModText::Tr("30 秒 · 换场血量×1.5 · 夜晚起植物僵尸","30s / HP x1.5 per scene / ZomBotany at night");
    case RunRules::NIGHTMARE: return endless ? ModText::Tr("18 秒准备 · 植物僵尸 · 双重强化","18s / ZomBotany / 2 boosts") :
        ModText::Tr("18 秒 · 换场血量×1.65 · 植物僵尸 · 双强化","18s / HP x1.65 per scene / ZomBotany / 2 boosts");
    default: return ModText::Tr("30 秒准备 · 标准波次 · 每阶段 1 条强化","30s / Normal waves / 1 boost");
    }
}
inline std::string Summary(int tier, bool endless, bool custom, bool random) {
    std::string line = custom ? std::string(ModText::Tr("自定义 · ","Custom / ")) + Name(tier) :
        std::string(Name(tier)) + " · " + Hint(tier, endless);
    if (random) line += ModText::Tr(" · 正面增益 ×2"," / Buffs x2");
    return line;
}
}
