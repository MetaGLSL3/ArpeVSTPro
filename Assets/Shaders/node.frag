#version 150

uniform float uGlowExtent;

in vec4 vColour;
in vec2 vLocal;
in float vRing;

out vec4 fragColour;

void main()
{
    float radius = length(vLocal);
    float disc = 1.0 - smoothstep(0.85, 1.0, radius);
    float ring = 1.0 - smoothstep(0.08, 0.18, abs(radius - 1.0));
    float shape = mix(disc, ring, vRing);
    float glow = pow(max(0.0, 1.0 - radius / uGlowExtent), 2.0) * 0.6;
    fragColour = vec4(vColour.rgb, vColour.a * clamp(shape + glow, 0.0, 1.0));
}
