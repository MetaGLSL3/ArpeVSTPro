#include "Core/Song/SongRenderer.h"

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
            add(frame,
                {frame.barStart + change.beat, length, static_cast<std::uint8_t>(voicing[voice]), kVoiceVelocity,
                 PartId::Voices, static_cast<std::uint8_t>(voice), true, 0.0f},
                output);
    }
}

void SongRenderer::planBass(const BarFrame& frame, BarEvents& output) noexcept
{
    BassSettings settings = frame.settings.bass;
    settings.meter = frame.plan.meter;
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
    comp.prepare(settings, local);
    CompBar notes;
    comp.planBar(settings, local, frame.context.bar, notes);
    for (const auto& note : notes)
    {
        const double beat = note.ppq - frame.barStart;
        compMap.mark(beat);
        add(frame,
            {note.ppq, note.length, note.pitch, note.velocity, PartId::Comp, note.voice, isChangeBeat(frame, beat),
             0.0f},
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
    TransitionEffects::generateArp(
        frame.settings.arp, frame.window, frame.barStart, frame.barStart + frame.beatsPerBar,
        [&](double ppq) { return voicingAt(frame, ppq); },
        [&](const NoteEvent& event) {
            add(frame,
                {event.ppq, event.lengthBeats, event.note, event.velocity, PartId::Arp, event.voice,
                 isChangeBeat(frame, event.ppq - frame.barStart), 0.0f},
                output);
        });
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

    anchorEntries(frame, output);
    humanize(frame, output);
    std::sort(output.begin(), output.end(), earlier);
}
}
