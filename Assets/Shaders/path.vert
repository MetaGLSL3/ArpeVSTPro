#version 150

uniform vec4 uStartControl[64];
uniform vec4 uControlEnd[64];
uniform vec4 uColour[64];
uniform vec2 uViewport;
uniform float uHalfWidth;

in vec2 aParameter;

out vec4 vColour;
out float vSide;
out float vT;

vec2 bezier(vec2 a, vec2 b, vec2 c, vec2 d, float t)
{
    float u = 1.0 - t;
    return u * u * u * a + 3.0 * u * u * t * b + 3.0 * u * t * t * c + t * t * t * d;
}

vec2 tangent(vec2 a, vec2 b, vec2 c, vec2 d, float t)
{
    float u = 1.0 - t;
    return 3.0 * u * u * (b - a) + 6.0 * u * t * (c - b) + 3.0 * t * t * (d - c);
}

void main()
{
    int i = gl_InstanceID;
    vec2 a = uStartControl[i].xy;
    vec2 b = uStartControl[i].zw;
    vec2 c = uControlEnd[i].xy;
    vec2 d = uControlEnd[i].zw;
    float t = aParameter.x;
    vec2 direction = tangent(a, b, c, d, t);
    direction = length(direction) > 0.0001 ? normalize(direction) : vec2(1.0, 0.0);
    vec2 normal = vec2(-direction.y, direction.x);
    vec2 position = bezier(a, b, c, d, t) + normal * aParameter.y * uHalfWidth;
    vec2 clip = position / uViewport * 2.0 - 1.0;
    gl_Position = vec4(clip.x, -clip.y, 0.0, 1.0);
    vColour = uColour[i];
    vSide = aParameter.y;
    vT = t;
}
