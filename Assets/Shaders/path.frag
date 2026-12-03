#version 150

uniform float uDash;

in vec4 vColour;
in float vSide;
in float vT;

out vec4 fragColour;

void main()
{
    float distanceFromCore = abs(vSide);
    float core = 1.0 - smoothstep(0.18, 0.30, distanceFromCore);
    float glow = pow(max(0.0, 1.0 - distanceFromCore), 2.5) * 0.55;
    float dash = mix(1.0, step(0.45, fract(vT * 14.0)), uDash);
    fragColour = vec4(vColour.rgb, vColour.a * clamp(core + glow, 0.0, 1.0) * dash);
}
