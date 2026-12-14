#ifndef SYSTEMCONFIG_H
#define SYSTEMCONFIG_H

namespace SystemConfig
{
constexpr int FishCount = 10;
constexpr int StartPercent = 50;  // 严格大于
constexpr int StopPercent = 30;   // 严格小于
constexpr int SampleMs = 60 * 1000;
constexpr int PumpReviewMs = 10 * SampleMs;
constexpr int ConfirmGapMs = 2000;
constexpr int FrameTimeoutMs = 10000;
constexpr int MaxRoundMs = 45000;
constexpr int PumpGpio = 12;       // BCM12，排针 32，高电平吸合
constexpr float Confidence = 0.52f;
static_assert(FishCount > 0 && StopPercent < StartPercent, "Invalid fish thresholds");
}

#endif
