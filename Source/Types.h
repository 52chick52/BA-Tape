#pragma once
namespace ba {
struct Cue { float time; float advance; float confidence; };
enum class PhaseIssue { none, guide, track, attacks, variable, clock };
struct Phase {
    float advance;
    bool invert;
    float confidence;
    int layers=0; // Number of paired attacks for the body match. Zero for mic correlation.
    PhaseIssue issue=PhaseIssue::none;
    float bodyHz=0,poleHz=0;
    // Signed interaction relative to the sum of the solo powers.
    float before=0,after=0;
    // 60 to 400 Hz. Common normalization retains relative level.
    static constexpr int points=35;
    struct Point {float solo=0,original=0,aligned=0;} plot[points]{};
};
}
