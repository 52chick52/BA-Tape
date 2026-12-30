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
};
}
