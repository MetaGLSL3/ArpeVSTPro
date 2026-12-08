#include "Core/Improv/NoteSafetyGuard.h"
#include "Core/Song/SongRenderer.h"

#include <algorithm>
#include <cmath>

#include "Core/Band/GrooveLibrary.h"
#include "Core/Song/HarmonyPlanner.h"
#include "Core/Song/Humanizer.h"
#include "Core/Song/SongConductor.h"
#include "Core/Song/TransitionEffects.h"

namespace arpe
{
namespace
{
constexpr double kBeatTolerance = 1.0e-9;
constexpr double kEntryLength = 1.0;
constexpr int kOctave = 12;
constexpr int kHighestMidiNote = 127;
constexpr int kNoPitchDistance = kHighestMidiNote + 1;

bool sameBeat(double a, double b) noexcept
{
    return std::abs(a - b) < kBeatTolerance;
}

int pitchInRange(int pitchClass, int low) noexcept
{
    const int offset = ((pitchClass - low) % kOctave + kOctave) % kOctave;
    return low + offset;
}

bool earlier(const SongEvent& a, const SongEvent& b) noexcept
{
    if (a.ppq != b.ppq)
        return a.ppq < b.ppq;
    if (a.part != b.part)
        return a.part < b.part;
    if (a.voice != b.voice)
        return a.voice < b.voice;
    return a.pitch < b.pitch;
}
}

void SongRenderer::prepare(const SongPlan& plan, const SongRenderSettings& settings)
{
    voicings = HarmonyPlanner::voiceChain(plan, settings.voicing);
    invalidate();
}

int SongRenderer::entryBar(const BarContext& context, PartId part, const SectionMatrix& matrix) noexcept
{
    for (int bar = 0; bar < context.barsInSection; ++bar)
        if (SectionProfile::partActive(context.sectionType, part, bar, context.barsInSection, &matrix))
            return bar;
    return context.barsInSection;
}

bool SongRenderer::partPlays(const BarFrame& frame, PartId part) const noexcept
{
    return frame.settings.enabled[indexOf(part)] &&
           SectionProfile::partActive(frame.context.sectionType, part, frame.context.barInSection,
                                      frame.context.barsInSection, &frame.settings.matrix);
}

bool SongRenderer::isChangeBeat(const BarFrame& frame, double beatInBar) const noexcept
{
    for (const auto& change : frame.context.chordChanges)
        if (sameBeat(change.beat, beatInBar))
            return true;
    return false;
}

const Voicing& SongRenderer::voicingAt(const BarFrame& frame, double ppq) const noexcept
{
    static const Voicing empty{};
    std::size_t index = frame.context.chordIndex;
    for (const auto& change : frame.context.chordChanges)
        if (frame.barStart + change.beat <= ppq + kBeatTolerance)
            index = change.chordIndex;
    return index < voicings.size() ? voicings[index] : empty;
}

void SongRenderer::add(const BarFrame& frame, SongEvent event, BarEvents& output) const noexcept
{
    if (TransitionEffects::shape(frame.window, event.ppq, event.length))
        output.push_back(event);
}

void SongRenderer::buildLocalProgression(const BarFrame& frame) noexcept
{
    const auto& context = frame.context;
    FixedVector<ChordSlot, kMaxBarChordChanges + 1> bar;
    double cursor = 0.0;
    Chord current = context.chord;
    for (const auto& change : context.chordChanges)
    {
        if (change.beat > cursor + kBeatTolerance)
            bar.push_back({current, static_cast<float>(change.beat - cursor)});
        cursor = change.beat;
        current = change.chord;
    }
    bar.push_back({current, static_cast<float>(frame.beatsPerBar - cursor)});

    const int nextBar = context.bar + 1;
    const Chord following = nextBar < frame.plan.totalBars
                                ? frame.plan.chords[frame.plan.barChords[static_cast<std::size_t>(nextBar)]].chord
                                : context.nextChord;
    const ChordSlot followingSlot{following, static_cast<float>(frame.beatsPerBar)};

    auto& slots = local.progression.slots;
    slots.clear();
    const bool oddBar = context.bar % 2 != 0;
    if (oddBar)
        slots.push_back(followingSlot);
    for (const auto& slot : bar)
        slots.push_back(slot);
    if (!oddBar)
        slots.push_back(followingSlot);

    localRevision = localRevision + 1 == 0 ? 1 : localRevision + 1;
    local.progression.revision = localRevision;
    local.analysis = KeyAnalyzer::analyze(local.progression);
}

void SongRenderer::planVoices(const BarFrame& frame, BarEvents& output) const noexcept
{
    for (const auto& change : frame.context.chordChanges)
    {
        if (change.chordIndex >= voicings.size())
            continue;
        const auto& voicing = voicings[change.chordIndex];
        const float length = frame.plan.chords[change.chordIndex].lengthInBeats;
        for (std::size_t voice = 0; voice < voicing.size(); ++voice)
        {
            int pitch = voicing[voice];
            if (frame.context.sectionType == SectionType::Chorus &&
                voice == voicing.size() - 1)
                pitch = std::min(pitch + SectionProfile::row(SectionType::Chorus).topVoiceLift, kHighestMidiNote);
            const float sustain = SectionProfile::row(frame.context.sectionType).softVoices
                                      ? static_cast<float>(frame.beatsPerBar)
                                      : length;
            const std::uint8_t velocity =
                SectionProfile::row(frame.context.sectionType).softVoices ? kLightVoiceVelocity : kVoiceVelocity;
            add(frame,
                {frame.barStart + change.beat, sustain, static_cast<std::uint8_t>(pitch), velocity,
                 PartId::Voices, static_cast<std::uint8_t>(voice), true, 0.0f, false},
                output);
        }
    }
}

void SongRenderer::planBass(const BarFrame& frame, BarEvents& output) noexcept
{
    BassSettings settings = frame.settings.bass;
    settings.meter = frame.plan.meter;
    settings.intensity = frame.context.intensityStart;
    settings.sectionAware = true;
    switch (SectionProfile::row(frame.context.sectionType).bass)
    {
    case BassFigure::Eighths:
        settings.style = BassStyle::RootEighths;
        break;
    case BassFigure::RootPedal:
        settings.style = BassStyle::Pedal;
        break;
    case BassFigure::Normal:
        if (frame.context.sectionType == SectionType::Verse)
            settings.style = BassStyle::TwoFeel;
        break;
    }

    if (frame.context.isFirstBarOfSong &&
        SectionProfile::row(frame.context.sectionType).bass != BassFigure::RootPedal)
    {
        const int pitch = pitchInRange(frame.context.chord.bass, settings.low);
        bassMap.mark(0.0);
        add(frame, {frame.barStart, static_cast<float>(frame.beatsPerBar), static_cast<std::uint8_t>(pitch),
                    BassEngine::kAccentVelocity, PartId::Bass, 0, true, 0.0f, false},
            output);
        return;
    }
    if (frame.context.isLastBarOfSong)
    {
        const int pitch = pitchInRange(frame.context.chord.bass, settings.low);
        bassMap.mark(0.0);
        add(frame, {frame.barStart, static_cast<float>(frame.beatsPerBar), static_cast<std::uint8_t>(pitch),
                    BassEngine::kAccentVelocity, PartId::Bass, 0, true, 0.0f, false},
            output);
        return;
    }

    BassBar notes;
    BassEngine::planBar(settings, local, frame.context.bar, notes);
    for (const auto& note : notes)
    {
        const double beat = note.ppq - frame.barStart;
        bassMap.mark(beat);
        add(frame, {note.ppq, note.length, note.pitch, note.velocity, PartId::Bass, 0, isChangeBeat(frame, beat), 0.0f},
            output);
    }
}

void SongRenderer::planComp(const BarFrame& frame, BarEvents& output) noexcept
{
    CompSettings settings = frame.settings.comp;
    settings.meter = frame.plan.meter;
    settings.sectionAware = true;
    if (frame.context.sectionType == SectionType::Chorus)
    {
        settings.low = std::max(0, settings.low - kOctave);
        settings.high = std::min(kHighestMidiNote, settings.high + kOctave);
    }
    settings.rolled = settings.followed == ImprovStyle::Ballad ||
                      frame.context.sectionType == SectionType::Breakdown;
    settings.rollSpreadMs = settings.rolled ? 30.0f : 0.0f;
    comp.prepare(settings, local);
    CompBar notes;
    comp.planBar(settings, local, frame.context.bar, notes);
    for (const auto& note : notes)
    {
        const double beat = note.ppq - frame.barStart;
        compMap.mark(beat);
        add(frame,
            {note.ppq, note.length, note.pitch, note.velocity, PartId::Comp, note.voice,
             isChangeBeat(frame, beat) || settings.rolled,
             note.offsetMs, false},
            output);
    }
}

void SongRenderer::planDrums(const BarFrame& frame, BarEvents& output) const noexcept
{
    DrumSettings settings = frame.settings.drums;
    settings.meter = frame.plan.meter;
    DrumBar notes;
    DrumEngine::planBar(settings, frame.context, DrumAttackMaps{&bassMap, &compMap}, frame.context.bar, notes);
    for (const auto& note : notes)
    {
        const bool anchor = note.anchor || isChangeBeat(frame, note.ppq - frame.barStart);
        add(frame,
            {note.ppq, note.length, note.pitch, note.velocity, PartId::Drums, 0, anchor, anchor ? 0.0f : note.offsetMs},
            output);
    }
}

void SongRenderer::planArp(const BarFrame& frame, BarEvents& output) const noexcept
{
    ArpSettings settings = frame.settings.arp;
    const auto& profile = SectionProfile::row(frame.context.sectionType);
    if (frame.context.sectionType == SectionType::Verse)
        settings.octaves = 1;
    if (frame.context.sectionType == SectionType::Chorus)
    {
        if (TransitionEffects::hasDoubledRate(settings.rate))
            settings.rate = TransitionEffects::doubledRate(settings.rate);
        settings.octaves = std::clamp(settings.octaves + 1, Arpeggiator::kMinOctaves, Arpeggiator::kMaxOctaves);
    }
    if (frame.context.sectionType == SectionType::PreChorus &&
        frame.context.barInSection + profile.arpDoubleRateBarsBeforeEnd >= frame.context.barsInSection &&
        TransitionEffects::hasDoubledRate(settings.rate))
        settings.rate = TransitionEffects::doubledRate(settings.rate);

    TransitionEffects::generateArp(
        settings, frame.window, frame.barStart, frame.barStart + frame.beatsPerBar,
        [&](double ppq) { return voicingAt(frame, ppq); },
        [&](const NoteEvent& event) {
            add(frame,
                {event.ppq, event.lengthBeats, event.note, event.velocity, PartId::Arp, event.voice,
                 isChangeBeat(frame, event.ppq - frame.barStart), 0.0f},
                output);
        });
}

void SongRenderer::planImprov(const BarFrame& frame, BarEvents& output) const noexcept
{
    if (frame.context.barInSection == 0)
        return;

    ImprovSettings settings = frame.settings.improv;
    settings.meter = frame.plan.meter;
    settings.intensityOverride = SectionProfile::improvIntensityAt(
        frame.plan, frame.context.bar, 0.0, frame.beatsPerBar);

    PhraseRequest request;
    request.source = &local;
    request.songPlan = &frame.plan;
    request.arcPlanning = true;
    request.settings = settings;
    request.style = styleProfile(settings.style);

    PhraseSlot slot = PhrasePlanner::slotContaining(settings, frame.barStart);
    PhrasePlan plan;
    PhrasePlanner::plan(request, slot, plan);

    const bool finalSoloBar =
        frame.context.sectionType == SectionType::Solo &&
        frame.context.barInSection + 1 == frame.context.barsInSection;

    for (std::size_t index = 0; index < plan.notes.size(); ++index)
    {
        const PlannedNote& note = plan.notes[index];
        if (note.ppq < frame.barStart || note.ppq >= frame.barStart + frame.beatsPerBar)
            continue;

        int pitch = note.note;
        bool structural = note.structural;
        if (finalSoloBar)
            structural = true;

        add(frame,
            {note.ppq, note.length, static_cast<std::uint8_t>(std::clamp(pitch, 0, kHighestMidiNote)),
             note.velocity, PartId::Improv, 0, structural, 0.0f, structural},
            output);
    }
}

void SongRenderer::anchorEntries(const BarFrame& frame, BarEvents& output) const noexcept
{
    const auto& context = frame.context;
    for (const auto part : {PartId::Voices, PartId::Bass, PartId::Comp, PartId::Drums, PartId::Arp})
    {
        if (!partPlays(frame, part) || context.barInSection != entryBar(context, part, frame.settings.matrix))
            continue;
        bool onDownbeat = false;
        for (auto& event : output)
            if (event.part == part && sameBeat(event.ppq, frame.barStart))
            {
                event.humanizeExempt = true;
                event.offsetMs = 0.0f;
                onDownbeat = true;
            }
        if (onDownbeat)
            continue;

        const auto& voicing = voicingAt(frame, frame.barStart);
        const auto entry = [&](int pitch) {
            add(frame,
                {frame.barStart, static_cast<float>(kEntryLength), static_cast<std::uint8_t>(pitch), kDownbeatVelocity,
                 part, 0, true, 0.0f},
                output);
        };
        switch (part)
        {
        case PartId::Bass:
            entry(pitchInRange(context.chord.bass, frame.settings.bass.low));
            break;
        case PartId::Comp:
            for (const int pitch : CompEngine::place(context.chord, frame.settings.comp.voicing,
                                                     frame.settings.comp.low, frame.settings.comp.high))
                entry(pitch);
            break;
        case PartId::Drums:
            entry(GmDrum::kKick);
            break;
        case PartId::Voices:
            for (const int pitch : voicing)
                entry(pitch);
            break;
        case PartId::Arp:
            if (voicing.size() > 0)
                entry(voicing[0]);
            break;
        case PartId::Improv:
            break;
        }
    }
}

void SongRenderer::humanize(const BarFrame& frame, BarEvents& output) const noexcept
{
    for (auto& event : output)
        if (!event.humanizeExempt && event.part != PartId::Drums)
            event.offsetMs = static_cast<float>(Humanizer::offsetMs(frame.settings.seed, frame.context.bar, event.part,
                                                                    AttackMap::tickOf(event.ppq - frame.barStart),
                                                                    frame.settings.humanize));
}

void SongRenderer::planBar(const SongPlan& plan, const SongRenderSettings& settings, int bar,
                           BarEvents& output) noexcept
{
    const BarContext context = SongConductor::contextFor(plan, bar);
    bassMap.reset(plan.meter);
    compMap.reset(plan.meter);
    if (!context.active)
        return;

    const double beatsPerBar = plan.meter.beatsPerBar();
    const BarFrame frame{plan,
                         settings,
                         context,
                         TransitionPlanner::windowOf(plan, context.sectionIndex, beatsPerBar),
                         plan.meter.barStart(bar),
                         beatsPerBar};
    buildLocalProgression(frame);

    if (partPlays(frame, PartId::Voices))
        planVoices(frame, output);
    if (partPlays(frame, PartId::Bass))
        planBass(frame, output);
    if (partPlays(frame, PartId::Comp))
        planComp(frame, output);
    if (partPlays(frame, PartId::Drums))
        planDrums(frame, output);
    if (partPlays(frame, PartId::Arp))
        planArp(frame, output);
    if (partPlays(frame, PartId::Improv))
        planImprov(frame, output);

    anchorEntries(frame, output);
    humanize(frame, output);
    std::sort(output.begin(), output.end(), earlier);

    const bool finalSoloBar =
        context.sectionType == SectionType::Solo && context.barInSection + 1 == context.barsInSection;
    if (finalSoloBar && context.hasNextSection)
    {
        const Chord& next = context.nextChord;
        const bool minorThird = next.quality == ChordQuality::Minor ||
                                next.quality == ChordQuality::Minor7 ||
                                next.quality == ChordQuality::MinorMajor7 ||
                                next.quality == ChordQuality::MinorSix ||
                                next.quality == ChordQuality::HalfDiminished ||
                                next.quality == ChordQuality::Diminished ||
                                next.quality == ChordQuality::Diminished7;
        const std::array<int, 3> candidates{
            next.root, pitchClassOf(next.root + (minorThird ? 3 : 4)), pitchClassOf(next.root + 7)};
        for (std::size_t index = output.size(); index > 0; --index)
        {
            SongEvent& event = output[index - 1];
            if (event.part != PartId::Improv || event.ppq < frame.barStart ||
                event.ppq >= frame.barStart + frame.beatsPerBar)
                continue;

            int best = -1;
            int bestDistance = kNoPitchDistance;
            const int low = std::clamp(settings.improv.low, 0, kHighestMidiNote);
            const int high = std::clamp(settings.improv.high, low, kHighestMidiNote);
            SafetyContext safety;
            safety.source = &local;
            safety.songPlan = &frame.plan;
            safety.style = settings.improv.style;
            safety.safety = settings.improv.safety;
            safety.low = low;
            safety.high = high;
            safety.meter = frame.plan.meter;
            const auto sounds = [&](int pitch) {
                if (safety.safety == ImprovSafety::Free)
                    return true;
                const PlannedNote anchored{event.ppq, event.length, static_cast<std::uint8_t>(pitch)};
                return NoteSafetyGuard::classify(safety, &anchored, 1, 0) == WrongNote::None;
            };
            for (int pitch = low; pitch <= high; ++pitch)
                if (std::any_of(candidates.begin(), candidates.end(),
                                [&](int pitchClass) { return pitchClassOf(pitch) == pitchClass; }) &&
                    sounds(pitch))
                {
                    const int distance = std::abs(pitch - static_cast<int>(event.pitch));
                    if (distance < bestDistance)
                    {
                        best = pitch;
                        bestDistance = distance;
                    }
                }
            if (best >= 0)
            {
                event.pitch = static_cast<std::uint8_t>(best);
                event.structural = true;
            }
            else
                event.structural = false;
            break;
        }
    }
}
}
