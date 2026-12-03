#version 150

uniform vec4 uNode[128];
uniform vec4 uColour[128];
uniform vec2 uViewport;
uniform float uGlowExtent;

in vec2 aCorner;

out vec4 vColour;
out vec2 vLocal;
out float vRing;

void main()
{
    vec4 node = uNode[gl_InstanceID];
    vec2 local = aCorner * uGlowExtent;
    vec2 position = node.xy + local * node.z;
    vec2 clip = position / uViewport * 2.0 - 1.0;
    gl_Position = vec4(clip.x, -clip.y, 0.0, 1.0);
    vColour = uColour[gl_InstanceID];
    vLocal = local;
    vRing = node.w;
}
