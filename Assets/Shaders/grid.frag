#version 150

uniform vec2 uViewport;
uniform float uPitchLow;
uniform float uPitchHigh;
uniform int uChordMask;
uniform int uScaleMask;
uniform int uNextMask;
uniform float uBeatOffset;
uniform float uPixelsPerBeat;
uniform float uPlayheadX;
uniform float uChangeX;
uniform float uBeatsPerBar;
uniform vec3 uBackground;
uniform vec3 uBlackRow;
uniform vec3 uScaleTint;
uniform vec3 uChordTint;
uniform vec3 uNextTint;
uniform vec3 uLine;

out vec4 fragColour;

const int blackKeys = 1354;

bool contains(int mask, int pitchClass)
{
    return ((mask >> pitchClass) & 1) != 0;
}

float lineStrength(float distanceInPixels)
{
    return 1.0 - smoothstep(0.5, 1.5, distanceInPixels);
}

void main()
{
    vec2 pixel = vec2(gl_FragCoord.x, uViewport.y - gl_FragCoord.y);
    float highEdge = uPitchHigh + 0.5;
    float lowEdge = uPitchLow - 0.5;
    float pitch = mix(highEdge, lowEdge, pixel.y / uViewport.y);
    float note = floor(pitch + 0.5);
    int pitchClass = int(mod(note, 12.0));
    float rowPixels = uViewport.y / (highEdge - lowEdge);

    vec3 colour = contains(blackKeys, pitchClass) ? uBlackRow : uBackground;
    if (contains(uScaleMask, pitchClass))
        colour = mix(colour, uScaleTint, 0.05);
    if (contains(uChordMask, pitchClass))
        colour = mix(colour, uChordTint, 0.13);
    if (pixel.x >= uChangeX && contains(uNextMask, pitchClass))
        colour = mix(colour, uNextTint, 0.10);

    float rowFraction = fract(pitch + 0.5);
    float rowDistance = min(rowFraction, 1.0 - rowFraction) * rowPixels;
    colour = mix(colour, uLine, lineStrength(rowDistance) * 0.18);

    float beat = uBeatOffset + (pixel.x - uPlayheadX) / uPixelsPerBeat;
    float nearestBeat = floor(beat + 0.5);
    float beatDistance = abs(beat - nearestBeat) * uPixelsPerBeat;
    float barPosition = beat / uBeatsPerBar;
    float barDistance = abs(barPosition - floor(barPosition + 0.5)) * uBeatsPerBar * uPixelsPerBeat;
    float lineAmount = max(lineStrength(beatDistance) * 0.4, lineStrength(barDistance) * 0.8);
    colour = mix(colour, uLine, lineAmount);

    fragColour = vec4(colour, 1.0);
}
