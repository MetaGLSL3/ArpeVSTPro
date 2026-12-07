#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <set>
#include <vector>

#include "Core/Improv/ImprovMetrics.h"
#include "Core/Improv/MotifEngine.h"
#include "Core/Improv/PhrasePlanner.h"
#include "Core/Theory/Note.h"
#include "ImprovCorpus.h"

namespace
{
using arpe::Motif;
using arpe::MotifEngine;
using arpe::MotifNote;
using arpe::MotifOperation;
using arpe::PhrasePlanner;

constexpr std::uint16_t kCMajor = arpe::intervalMask({0, 2, 4, 5, 7, 9, 11});
constexpr int kAnchor = 60;

Motif cegA()
{
    Motif motif;
    const std::array<int, 4> steps{0, 2, 4, 5};
    for (int index = 0; index < 4; ++index)
    {
        MotifNote note;
        note.tick = static_cast<std::int16_t>(index * 6);
        note.duration = 6;
        note.step = static_cast<std::int8_t>(steps[static_cast<std::size_t>(index)]);
        motif.push(note);
    }
    return motif;
}

std::vector<int> pitchesOf(const Motif& motif)
{
    std::array<int, arpe::kMaxMotifNotes> pitches{};
    MotifEngine::realize(motif, kAnchor, kCMajor, 36, 96, pitches.data());
    return {pitches.begin(), pitches.begin() + motif.count};
}

std::vector<int> ticksOf(const Motif& motif)
{
    std::vector<int> ticks;
    for (int index = 0; index < motif.count; ++index)
        ticks.push_back(motif.notes[static_cast<std::size_t>(index)].tick);
    return ticks;
}

std::vector<int> durationsOf(const Motif& motif)
{
    std::vector<int> values;
    for (int index = 0; index < motif.count; ++index)
        values.push_back(motif.notes[static_cast<std::size_t>(index)].duration);
    return values;
}

std::vector<int> stepsOf(const Motif& motif)
{
    std::vector<int> values;
    for (int index = 0; index < motif.count; ++index)
        values.push_back(motif.notes[static_cast<std::size_t>(index)].step);
    return values;
}

std::vector<int> onsetTicks(const arpe::PhrasePlan& plan, double limitBeats)
{
    std::vector<int> ticks;
    for (const auto& note : plan.notes)
    {
        const double beat = note.ppq - plan.startPpq;
        if (beat >= 0.0 && beat < limitBeats)
            ticks.push_back(static_cast<int>(std::lround(beat * arpe::kTicksPerBeat)));
    }
    return ticks;
}

std::vector<int> phraseSignature(const arpe::PhrasePlan& plan)
{
    std::vector<int> signature;
    for (const auto& note : plan.notes)
    {
        signature.push_back(static_cast<int>(std::lround((note.ppq - plan.startPpq) * arpe::kTicksPerBeat)));
        signature.push_back(note.note);
    }
    return signature;
}

double similarityOfPairs(const arpe::PhraseRequest& request, int bars, int& pairs, int& similar)
{
    const auto plans = arpetest::planBars(request, bars);
    pairs = 0;
    similar = 0;
    for (std::size_t index = 0; index + 1 < plans.size(); ++index)
    {
        if (plans[index].slot.index / PhrasePlanner::kPhrasesPerFrame != plans[index + 1].slot.index / PhrasePlanner::kPhrasesPerFrame)
            continue;
        const double shorter = std::min(plans[index].endPpq - plans[index].startPpq,
                                        plans[index + 1].endPpq - plans[index + 1].startPpq);
        const auto first = onsetTicks(plans[index], shorter);
        const auto second = onsetTicks(plans[index + 1], shorter);
        ++pairs;
        similar += arpe::ImprovMetrics::rhythmicSimilarity(first.data(), first.size(), second.data(), second.size()) >= 0.6 ? 1 : 0;
    }
    return pairs == 0 ? 0.0 : static_cast<double>(similar) / pairs;
}
}

TEST_CASE("every motif operation gives its exact result on C E G A", "[improv][motif]")
{
    const Motif source = cegA();
    CHECK(pitchesOf(source) == std::vector<int>{60, 64, 67, 69});

    CHECK(MotifEngine::develop(source, MotifOperation::Repeat) == source);

    const Motif sequence = MotifEngine::develop(source, MotifOperation::DiatonicSequence, 1);
    CHECK(pitchesOf(sequence) == std::vector<int>{62, 65, 69, 71});
    CHECK(pitchesOf(MotifEngine::develop(source, MotifOperation::DiatonicSequence, -2)) ==
          std::vector<int>{57, 60, 64, 65});

    CHECK(pitchesOf(MotifEngine::develop(source, MotifOperation::ChromaticSequence, 2)) ==
          std::vector<int>{62, 66, 69, 71});

    const Motif inversion = MotifEngine::develop(source, MotifOperation::Inversion);
    CHECK(stepsOf(inversion) == std::vector<int>{0, -2, -4, -5});
    CHECK(pitchesOf(inversion) == std::vector<int>{60, 57, 53, 52});

    const Motif retrograde = MotifEngine::develop(source, MotifOperation::Retrograde);
    CHECK(pitchesOf(retrograde) == std::vector<int>{69, 67, 64, 60});
    CHECK(ticksOf(retrograde) == ticksOf(source));

    const Motif augmented = MotifEngine::develop(source, MotifOperation::Augmentation);
    CHECK(ticksOf(augmented) == std::vector<int>{0, 12, 24, 36});
    CHECK(durationsOf(augmented) == std::vector<int>{12, 12, 12, 12});
    CHECK(pitchesOf(augmented) == pitchesOf(source));

    const Motif diminished = MotifEngine::develop(source, MotifOperation::Diminution);
    CHECK(ticksOf(diminished) == std::vector<int>{0, 3, 6, 9});
    CHECK(durationsOf(diminished) == std::vector<int>{3, 3, 3, 3});

    CHECK(ticksOf(MotifEngine::develop(source, MotifOperation::DisplaceEighth)) == std::vector<int>{6, 12, 18, 24});
    CHECK(ticksOf(MotifEngine::develop(source, MotifOperation::DisplaceBeat)) == std::vector<int>{12, 18, 24, 30});

    const Motif fragment = MotifEngine::develop(source, MotifOperation::Fragmentation);
    CHECK(pitchesOf(fragment) == std::vector<int>{60, 64, 60, 64});
    CHECK(ticksOf(fragment) == std::vector<int>{0, 6, 12, 18});

    const Motif extended = MotifEngine::develop(source, MotifOperation::Extension);
    REQUIRE(extended.count == 6);
    CHECK(extended.notes[4].free);
    CHECK(extended.notes[5].free);
    CHECK(ticksOf(extended) == std::vector<int>{0, 6, 12, 18, 24, 30});

    CHECK(pitchesOf(MotifEngine::develop(source, MotifOperation::VariedEnding)) == std::vector<int>{60, 64, 67, 67});
}

TEST_CASE("motif realization stays in range and walks the scale", "[improv][motif]")
{
    CHECK(MotifEngine::walkScale(60, 3, kCMajor) == 65);
    CHECK(MotifEngine::walkScale(60, -1, kCMajor) == 59);
    CHECK(MotifEngine::nearestInMask(61, arpe::intervalMask({0, 4, 7, 11}), 48, 84) == 60);

    Motif high = cegA();
    high.shift = 30;
    std::array<int, arpe::kMaxMotifNotes> pitches{};
    MotifEngine::realize(high, 60, kCMajor, 55, 80, pitches.data());
    for (int index = 0; index < high.count; ++index)
    {
        CHECK(pitches[static_cast<std::size_t>(index)] >= 55);
        CHECK(pitches[static_cast<std::size_t>(index)] <= 80);
    }
}

TEST_CASE("the motif memory keeps the last four motifs", "[improv][motif]")
{
    arpe::MotifMemory memory;
    CHECK(memory.size() == 0);
    for (int index = 0; index < 6; ++index)
    {
        Motif motif = cegA();
        motif.shift = static_cast<std::int8_t>(index);
        memory.push(motif);
    }
    CHECK(memory.size() == arpe::kMotifMemorySize);
    CHECK(memory.recent(0).shift == 5);
    CHECK(memory.recent(3).shift == 2);
}

TEST_CASE("similarity metrics", "[improv][motif]")
{
    const std::array<int, 4> first{0, 6, 12, 18};
    const std::array<int, 4> second{0, 6, 12, 24};
    CHECK(arpe::ImprovMetrics::rhythmicSimilarity(first.data(), 4, first.data(), 4) == 1.0);
    CHECK(arpe::ImprovMetrics::rhythmicSimilarity(first.data(), 4, second.data(), 4) == 0.6);
    CHECK(arpe::ImprovMetrics::rhythmicSimilarity(first.data(), 4, second.data(), 0) == 0.0);

    const std::array<int, 4> melodyA{60, 64, 67, 69};
    const std::array<int, 4> melodyB{60, 62, 67, 65};
    CHECK(arpe::ImprovMetrics::contourSimilarity(melodyA.data(), 4, melodyA.data(), 4) == 1.0);
    CHECK(arpe::ImprovMetrics::contourSimilarity(melodyA.data(), 4, melodyB.data(), 4) > 0.66);
    CHECK(arpe::ImprovMetrics::contourSimilarity(melodyA.data(), 4, melodyB.data(), 4) < 0.67);
    CHECK(arpe::ImprovMetrics::contourSimilarity(melodyA.data(), 1, melodyB.data(), 4) == 0.0);
}

TEST_CASE("a high motif setting repeats the rhythm of consecutive phrases", "[improv][motif]")
{
    int pairs = 0;
    int similar = 0;
    int totalPairs = 0;
    int totalSimilar = 0;
    int zeroPairs = 0;
    int zeroSimilar = 0;
    for (const auto& text : arpetest::corpusProgressions())
    {
        const arpetest::Package package{text};
        auto request = package.request();
        request.settings.phraseBars = 3;
        request.settings.density = 0.25f;
        for (std::uint64_t seed = 1; seed <= 4; ++seed)
        {
            request.settings.seed = seed;
            request.settings.motif = 1.0f;
            similarityOfPairs(request, 192, pairs, similar);
            totalPairs += pairs;
            totalSimilar += similar;
            request.settings.motif = 0.0f;
            similarityOfPairs(request, 192, pairs, similar);
            zeroPairs += pairs;
            zeroSimilar += similar;
        }
    }

    INFO("motif 100: " << totalSimilar << "/" << totalPairs << " motif 0: " << zeroSimilar << "/" << zeroPairs);
    CHECK(static_cast<double>(totalSimilar) >= 0.7 * totalPairs);
    CHECK(static_cast<double>(zeroSimilar) <= 0.25 * zeroPairs);
}

TEST_CASE("motif notes carry a shared identity while ordinary phrases remain untagged", "[improv][motif]")
{
    const arpetest::Package package{"Cmaj7 Am7 Dm7 G7"};
    auto motifRequest = package.request();
    motifRequest.settings.motif = 1.0f;
    motifRequest.settings.rest = 0.0f;
    const auto motifPlans = arpetest::planBars(motifRequest, 32);

    int taggedNotes = 0;
    int motifIdentity = 0;
    for (const auto& plan : motifPlans)
        for (const auto& note : plan.notes)
            if (note.motif > 0)
            {
                ++taggedNotes;
                if (motifIdentity == 0)
                    motifIdentity = note.motif;
                CHECK(note.motif == motifIdentity);
            }
    REQUIRE(taggedNotes > 0);

    motifRequest.settings.motif = 0.0f;
    for (const auto& plan : arpetest::planBars(motifRequest, 32))
        for (const auto& note : plan.notes)
            CHECK(note.motif == 0);
}

TEST_CASE("style motif bias activates motifs only for profiles that request them", "[improv][motif][style]")
{
    const auto motifPhraseShare = [](arpe::ImprovStyle style) {
        int phrases = 0;
        int motifPhrases = 0;
        for (const auto& text : arpetest::corpusProgressions())
        {
            const arpetest::Package package{text};
            auto request = package.request(style);
            request.settings.motif = 0.0f;
            for (std::uint64_t seed = 1; seed <= 16; ++seed)
            {
                request.settings.seed = seed;
                for (const auto& plan : arpetest::planBars(request, 64))
                {
                    ++phrases;
                    motifPhrases += std::any_of(plan.notes.begin(), plan.notes.end(),
                                                [](const auto& note) { return note.motif > 0; })
                                        ? 1
                                        : 0;
                }
            }
        }
        return phrases > 0 ? static_cast<double>(motifPhrases) / phrases : 0.0;
    };

    const double bebop = motifPhraseShare(arpe::ImprovStyle::Bebop);
    const double blues = motifPhraseShare(arpe::ImprovStyle::Blues);
    INFO("Bebop " << bebop << " Blues " << blues);
    CHECK(bebop == 0.0);
    CHECK(blues >= 0.2);
    CHECK(blues <= 0.4);
}

TEST_CASE("chord tones stay on strong onsets when every phrase develops a motif", "[improv][motif]")
{
    int strong = 0;
    int strongChord = 0;
    for (const auto& text : arpetest::corpusProgressions())
    {
        const arpetest::Package package{text};
        auto request = package.request();
        request.settings.motif = 1.0f;
        for (std::uint64_t seed = 1; seed <= 3; ++seed)
        {
            request.settings.seed = seed;
            const auto stats = arpetest::measure(package, request, 192);
            strong += stats.strongNotes;
            strongChord += stats.strongChordTones;
        }
    }
    REQUIRE(strong > 500);
    INFO(strongChord << "/" << strong);
    CHECK(static_cast<double>(strongChord) >= 0.75 * strong);
}

TEST_CASE("an answer ends on a more stable tone than its question", "[improv][motif]")
{
    const arpetest::Package package{"Cmaj7 Am7 Dm7 G7"};
    auto request = package.request();
    request.settings.rest = 0.0f;
    int questions = 0;
    int answers = 0;
    int questionRoots = 0;
    int answerRoots = 0;
    for (std::uint64_t seed = 1; seed <= 40; ++seed)
    {
        request.settings.seed = seed;
        request.style.anticipationProbability = 0.0f;
        for (const auto& plan : arpetest::planBars(request, 128))
        {
            const auto& last = plan.notes[plan.notes.size() - 1];
            const auto& chord = package.chordAt(last.ppq);
            const bool root = last.note % 12 == chord.root;
            if (plan.slot.index % 2 == 0)
            {
                ++questions;
                questionRoots += root ? 1 : 0;
            }
            else
            {
                ++answers;
                answerRoots += root ? 1 : 0;
            }
        }
    }
    REQUIRE(questions > 100);
    REQUIRE(answers > 100);
    CHECK(static_cast<double>(answerRoots) / answers > static_cast<double>(questionRoots) / questions + 0.1);
}

TEST_CASE("an answer opens with the rhythm of its question", "[improv][motif]")
{
    const arpetest::Package package{"Cmaj7 Am7 Dm7 G7"};
    auto request = package.request();
    request.settings.motif = 1.0f;
    request.settings.rest = 0.0f;
    int pairs = 0;
    int matching = 0;
    for (std::uint64_t seed = 1; seed <= 20; ++seed)
    {
        request.settings.seed = seed;
        const auto plans = arpetest::planBars(request, 128);
        for (std::size_t index = 0; index + 1 < plans.size(); ++index)
        {
            if (plans[index].slot.index % 2 != 0 || plans[index + 1].slot.index != plans[index].slot.index + 1)
                continue;
            ++pairs;
            matching += onsetTicks(plans[index], 2.0) == onsetTicks(plans[index + 1], 2.0) ? 1 : 0;
        }
    }
    REQUIRE(pairs > 100);
    INFO(matching << "/" << pairs);
    CHECK(static_cast<double>(matching) >= 0.9 * pairs);
}

TEST_CASE("motif phrases draw on the last four motifs of the frame", "[improv][motif]")
{
    const arpetest::Package package{"Cmaj7 Am7 Dm7 G7"};
    auto request = package.request();
    request.settings.motif = 1.0f;
    request.settings.rest = 0.0f;
    request.settings.phraseBars = 2;
    std::vector<std::vector<int>> openings;
    for (const auto& plan : arpetest::planBars(request, 64))
        openings.push_back(onsetTicks(plan, 4.0));
    std::vector<std::vector<int>> distinct;
    for (const auto& opening : openings)
        if (std::find(distinct.begin(), distinct.end(), opening) == distinct.end())
            distinct.push_back(opening);
    CHECK(distinct.size() > 1);
    CHECK(distinct.size() < openings.size());

    const auto slot = PhrasePlanner::slotAt(request.settings, 20);
    arpe::PhrasePlan first;
    arpe::PhrasePlan second;
    PhrasePlanner::plan(request, slot, first);
    PhrasePlanner::plan(request, slot, second);
    CHECK(first.notes.size() == second.notes.size());
    for (std::size_t index = 0; index < first.notes.size(); ++index)
        CHECK(first.notes[index] == second.notes[index]);
}

TEST_CASE("motif identity does not collapse into one repeated full-song phrase", "[improv][motif][quality]")
{
    const arpetest::Package package{"Cmaj7 Am7 Dm7 G7"};
    auto request = package.request();
    request.settings.motif = 1.0f;
    request.settings.rest = 0.0f;
    request.settings.phraseBars = 2;

    std::vector<std::vector<int>> signatures;
    for (const auto& plan : arpetest::planBars(request, 192))
        signatures.push_back(phraseSignature(plan));
    const std::set<std::vector<int>> distinct(signatures.begin(), signatures.end());

    int longestRun = signatures.empty() ? 0 : 1;
    int currentRun = longestRun;
    for (std::size_t index = 1; index < signatures.size(); ++index)
    {
        currentRun = signatures[index] == signatures[index - 1] ? currentRun + 1 : 1;
        longestRun = std::max(longestRun, currentRun);
    }
    INFO("phrases " << signatures.size() << " unique " << distinct.size() << " longest repeated run " << longestRun);
    REQUIRE(signatures.size() >= 24);
    CHECK(distinct.size() >= signatures.size() / 2);
    CHECK(longestRun <= 3);
}
