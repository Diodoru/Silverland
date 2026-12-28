// The scenes of the interface, path traced. Lengths are in centimetres: x to the right, y up, z
// towards the camera. The front of the gear is the plane z = 0, where one point of the interface
// covers exactly 1 / SCALE centimetre: the camera looks straight ahead through a shifted lens, so
// nothing on that plane is distorted.

cbuffer Constants : register(b0) {
    uint2 size;
    uint sampleIndex;
    uint isLit; // switches up, lamps and buttons on
    float pointsPerPixel;
    float3 padding;
};
RWStructuredBuffer<float4> sum : register(u0);
Texture2D<float> inkMask : register(t0);
Texture2D<float> logoDistance : register(t1);
SamplerState linearClamp : register(s0);

#if defined(SCENE_CAB)
#define SCALE 9.6
#elif defined(SCENE_RACK)
#define SCALE 20.0
#elif defined(SCENE_MICROPHONE)
#define SCALE 15.0
#elif defined(SCENE_FADER)
#define SCALE 20.0
#elif defined(SCENE_PEDALS)
#define SCALE 22.0
#else
#define SCALE 14.0
#endif

// Height of the camera.
#if defined(SCENE_RACK)
#define SCENE_HEIGHT 42
#elif defined(SCENE_CAB)
#define SCENE_HEIGHT 74
#elif defined(SCENE_PEDALS)
#define SCENE_HEIGHT 15
#else
#define SCENE_HEIGHT 58
#endif

static const float PI = 3.14159265;

// Materials.
#define TABLE 1
#define BLOCKS 2
#define GLOW 3
#define TOLEX 4
#define PANEL 5
#define CLOTH 6
#define PIPING 7
#define CHROME 8
#define TURNED 9      // aluminium turned on a lathe: the skirt and cap of the knobs
#define KNOB_BODY 10
#define LEATHER 11
#define RUBBER 12
#define HOLE 13
#define JEWEL 14
#define LOGO 15
#define CABLE 16
#define CONE 17
#define DUST_CAP 18
#define BAFFLE 19
#define ECHO_PANEL 20
#define REVERB_PANEL 21
#define GLASS 22
#define DIAL 23
#define BUTTON 24
#define CHEEK 25
#define SURROUND 26
#define MESH 27
#define BLACK_METAL 28
#define FADER_CAP 29
#define FLOOR 30
#define RED_PAINT 31
#define SILVER_PAINT 32
#define TEAL_PAINT 33
#define BLUE_PAINT 34
#define PAD 35
#define LED 36
#define RED_TIP 37
#define PATCH_CABLE 38

// ------------------------------------------------------------------------------------------------
// Chance.

static uint seed;
uint nextRandom() {
    seed = seed * 747796405u + 2891336453u;
    uint word = ((seed >> ((seed >> 28u) + 4u)) ^ seed) * 277803737u;
    return (word >> 22u) ^ word;
}
float random() { return nextRandom() * (1.0 / 4294967296.0); }
float2 random2() { return float2(random(), random()); }

float hash(float3 p) {
    p = frac(p * 0.1031);
    p += dot(p, p.zyx + 31.32);
    return frac((p.x + p.y) * p.z);
}
float3 hash3(float3 p) {
    return float3(hash(p), hash(p + 17.17), hash(p + 41.73));
}
float noise(float3 p) {
    float3 i = floor(p);
    float3 f = p - i;
    f = f * f * (3 - 2 * f);
    return lerp(lerp(lerp(hash(i), hash(i + float3(1, 0, 0)), f.x),
                     lerp(hash(i + float3(0, 1, 0)), hash(i + float3(1, 1, 0)), f.x), f.y),
                lerp(lerp(hash(i + float3(0, 0, 1)), hash(i + float3(1, 0, 1)), f.x),
                     lerp(hash(i + float3(0, 1, 1)), hash(i + float3(1, 1, 1)), f.x), f.y),
                f.z);
}
float fractal(float3 p) {
    return 0.5 * noise(p) + 0.27 * noise(p * 2.1 + 5.2) + 0.15 * noise(p * 4.3 + 11.7) +
           0.08 * noise(p * 8.9 + 23.1);
}
// Distance to the nearest and second nearest of scattered points: the grain of leather.
float2 cells(float3 p) {
    float3 i = floor(p);
    float2 nearest = 9;
    [loop] for (int x = -1; x <= 1; ++x)
        [loop] for (int y = -1; y <= 1; ++y)
            [loop] for (int z = -1; z <= 1; ++z) {
                float3 cell = i + float3(x, y, z);
                float d = length(cell + hash3(cell) - p);
                if (d < nearest.x)
                    nearest = float2(d, nearest.x);
                else
                    nearest.y = min(nearest.y, d);
            }
    return nearest;
}

// ------------------------------------------------------------------------------------------------
// Shapes.

float2 toWorld(float2 position) {
    return float2(position.x - 560, 720 - position.y) / SCALE;
}
float2 toPoints(float2 world) { return float2(world.x * SCALE + 560, 720 - world.y * SCALE); }

float box(float3 p, float3 b) {
    float3 q = abs(p) - b;
    return length(max(q, 0)) + min(max(q.x, max(q.y, q.z)), 0);
}
float roundBox(float3 p, float3 b, float r) { return box(p, b - r) - r; }
float rect(float2 p, float2 b) {
    float2 q = abs(p) - b;
    return length(max(q, 0)) + min(max(q.x, q.y), 0);
}
// A cylinder along z, its edges rounded.
float disc(float3 p, float radius, float halfDepth, float r) {
    float2 d = float2(length(p.xy) - radius, abs(p.z) - halfDepth) + r;
    return min(max(d.x, d.y), 0) + length(max(d, 0)) - r;
}
float capsule(float3 p, float3 a, float3 b, float ra, float rb) {
    float3 pa = p - a;
    float3 ba = b - a;
    float h = saturate(dot(pa, ba) / dot(ba, ba));
    return length(pa - ba * h) - lerp(ra, rb, h);
}
float smoothMin(float a, float b, float k) {
    float h = saturate(0.5 + 0.5 * (b - a) / k);
    return lerp(b, a, h) - k * h * (1 - h);
}
void add(inout float2 scene, float d, float material) {
    if (d < scene.x)
        scene = float2(d, material);
}

// A knob: turned aluminium skirt, ribbed black body, turned cap. `r` is the radius of the skirt.
void addKnob(inout float2 scene, float3 p, float r) {
    float bound = length(p.xy) - 1.1 * r;
    if (bound > 1 || p.z > 3 * r) {
        add(scene, max(bound, 0.3), TURNED);
        return;
    }
    float skirt = disc(p - float3(0, 0, 0.12 * r), r, 0.12 * r, 0.05 * r);
    // The skirt slopes up towards the body.
    skirt = max(skirt, (p.z - 0.24 * r) + 0.10 * (length(p.xy) - 0.72 * r));
    add(scene, skirt, TURNED);
    float angle = atan2(p.y, p.x);
    float ribs = 0.018 * r * abs(sin(24 * angle));
    float body = disc(p - float3(0, 0, 0.50 * r), 0.70 * r - ribs, 0.36 * r, 0.05 * r);
    add(scene, body * 0.8, KNOB_BODY);
    float cap = disc(p - float3(0, 0, 0.86 * r), 0.54 * r, 0.035 * r, 0.02 * r);
    add(scene, cap, TURNED + 0.5);
}

// A bat switch; up when `isUp`.
void addSwitch(inout float2 scene, float3 p, bool isUp, float s) {
    float bound = length(p.xy) - 1.6 * s;
    if (bound > 1) {
        add(scene, bound, CHROME);
        return;
    }
    // The nut has six sides.
    float2 q = abs(p.xy);
    float hexagon = max(q.x * 0.866 + q.y * 0.5, q.y) - 0.52 * s;
    add(scene, max(hexagon, abs(p.z - 0.10 * s) - 0.10 * s) - 0.02 * s, CHROME);
    add(scene, disc(p - float3(0, 0, 0.26 * s), 0.34 * s, 0.10 * s, 0.03 * s), CHROME);
    float way = isUp ? 1 : -1;
    add(scene,
        capsule(p, float3(0, 0, 0.3 * s), float3(0, way * 0.75 * s, 1.5 * s), 0.13 * s, 0.21 * s),
        CHROME);
}

// ------------------------------------------------------------------------------------------------
// The room: a wall of walnut blocks, like the diffuser of a studio, and a table of planks. Weak warm
// lamps are hidden in a few hollows of the wall, and behind some of the blocks.

static const float tableTop = 30.0 / SCALE;
static const float wallZ = -78;
static const float blockSize = 5.6;

float2 blockAt(float2 p) { return round(p / blockSize); }

/// Between 0 and 1, by steps: the wall has five depths.
float depthOf(float2 block) { return floor(5 * hash(float3(block, 4))) / 4; }

/// A few of the deepest blocks are missing.
bool isHollow(float2 block) {
#if defined(SCENE_RACK)
    // This one would light the name of another page, as if it were chosen.
    if (all(block == float2(-1, 6)))
        return false;
#endif
    return depthOf(block) == 0 && hash(float3(block, 8)) < 0.42;
}

void addRoom(inout float2 scene, float3 p) {
    add(scene, p.y - tableTop, TABLE);
    float wall = p.z - wallZ;
    if (wall > 8) {
        add(scene, wall - 6, BLOCKS);
        return;
    }
    add(scene, wall - 0.1, GLOW);
    float2 block = blockAt(p.xy);
    float2 q = p.xy - blockSize * block;
    if (!isHollow(block)) {
        float halfDepth = 0.15 + 2.8 * depthOf(block);
        float side = blockSize / 2 - 0.11;
        add(scene, roundBox(float3(q, wall - halfDepth), float3(side, side, halfDepth), 0.12), BLOCKS);
    }
    // The next block may be taller: never step over its edge.
    scene.x = min(scene.x, blockSize / 2 - max(abs(q.x), abs(q.y)) + 0.05);
}

#if defined(SCENE_AMP)

static const int KNOBS = 6;
static const float knobX[KNOBS] = {KNOB_X};
static const float switchX[3] = {SWITCH_X};

void addAmplifier(inout float2 scene, float3 p) {
    // The box, from the point (70, 222) to the point (1050, 668).
    float3 centre = float3(0, 19.64, -13.2);
    float3 extent = float3(35.0, 15.93, 14.8);
    float bound = box(p - centre, extent + float3(1, 6, 6));
    if (bound > 3) {
        add(scene, bound - 1, TOLEX);
        return;
    }

    float shell = roundBox(p - centre, extent, 1.3);
    // The opening of the front, 3.4 deep.
    float2 opening = float2(0, 19.5);
    float2 openingHalf = float2(33.14, 14.36);
    float front = rect(p.xy - opening, openingHalf);
    float body = max(shell, -max(front, -(p.z + 1.8)));
    add(scene, body, TOLEX);

    // Panel above, cloth below.
    float panelBottom = 23.43;
    add(scene, box(p - float3(0, 28.65, -0.5), float3(33.2, 5.25, 0.5)), PANEL);
    add(scene, box(p - float3(0, 14.2, -1.3), float3(33.2, 9.2, 0.5)), CLOTH);

    // Silver piping all around, and between the two.
    float around = length(float2(front + 0.18, p.z - 0.05)) - 0.20;
    add(scene, around, PIPING);
    float between = max(length(float2(p.y - panelBottom, p.z - 0.05)) - 0.24, abs(p.x) - 33.1);
    add(scene, between, PIPING);

    // Chrome corners, held by two screws.
    float3 c = float3(abs(p.x), abs(p.y - centre.y), p.z - 1.6);
    float3 corner = float3(35, 15.93, 0);
    float sphereCut = length(c - corner - float3(0.9, 0.9, 0.6)) - 4.6;
    float cap = max(max(roundBox(p - centre, extent + 0.13, 1.4), -shell), sphereCut);
    cap = max(cap, -max(front - 0.2, -(p.z + 4)));
    add(scene, cap, CHROME);
    add(scene, length(c - corner + float3(1.5, 0.55, 0.75) * float3(1, -0.0, 1)) - 0.0, CHROME);

    // Rubber feet.
    float3 foot = float3(abs(p.x) - 28.5, p.y - 2.9, abs(p.z + 13) - 10);
    add(scene, disc(foot.xzy, 1.9, 0.95, 0.2), RUBBER);

    // The handle: a leather strap that rises in the middle, on two chrome posts.
    float3 h = p - float3(0, 35.6, -9);
    if (box(h, float3(15, 5, 3)) < 2) {
        float along = clamp(h.x, -11.5, 11.5);
        float t = along / 11.5;
        float rise = 1.1 + 1.7 * (1 - t * t);
        float slope = -2 * 1.7 * t / 11.5;
        float across = (h.y - rise) / sqrt(1 + slope * slope);
        float2 section = abs(float2(across, h.z)) - float2(0.22, 1.05);
        float strap = length(max(section, 0)) + min(max(section.x, section.y), 0) - 0.16;
        add(scene, max(strap, abs(h.x) - 11.9) * 0.9, LEATHER);
        float3 post = float3(abs(h.x) - 11.4, h.y - 0.7, h.z);
        add(scene, roundBox(post, float3(0.95, 0.75, 1.3), 0.25), CHROME);
        add(scene, disc((post - float3(0, 0.75, 0)).xzy, 0.42, 0.16, 0.08), CHROME);
    } else {
        add(scene, box(h, float3(15, 5, 3)), LEATHER);
    }

    // The controls. Only the nearest knob matters.
    float controls = box(p - float3(0, 28.7, 2.1), float3(33, 5.2, 2.7));
    if (controls > 0.4) {
        add(scene, controls, CHROME);
    } else {
        float3 nearest = 1e3;
        [loop] for (int i = 0; i < KNOBS; ++i) {
            float3 q = p - float3(toWorld(float2(knobX[i], KNOB_Y)), 0);
            if (abs(q.x) < abs(nearest.x))
                nearest = q;
        }
        addKnob(scene, nearest, KNOB_RADIUS / SCALE);

        nearest = 1e3;
        [loop] for (int j = 0; j < 3; ++j) {
            float3 q = p - float3(toWorld(float2(switchX[j], SWITCH_Y)), 0);
            if (abs(q.x) < abs(nearest.x))
                nearest = q;
        }
        addSwitch(scene, nearest, isLit != 0, 0.75);
        addSwitch(scene, p - float3(toWorld(DIRTY), 0), isLit != 0, 1.15);
        addSwitch(scene, p - float3(toWorld(STANDBY), 0), isLit != 0, 1.15);

        float3 lamp = p - float3(toWorld(LAMP), 0);
        add(scene, max(disc(lamp - float3(0, 0, 0.25), 1.02, 0.25, 0.1),
                       -(length(lamp.xy) - 0.74)), CHROME);
        // A faceted dome.
        float facets = 0.03 * cos(8 * atan2(lamp.y, lamp.x));
        add(scene, (length(lamp * float3(1, 1, 0.85) - float3(0, 0, 0.1)) - 0.78 + facets) * 0.8,
            JEWEL);

        float3 jack = p - float3(toWorld(JACK), 0);
        add(scene, disc(jack - float3(0, 0, 0.12), 1.0, 0.12, 0.06), CHROME);
        add(scene, disc(jack - float3(0, 0, 0.35), 0.72, 0.2, 0.06), BLACK_METAL);
        // The plug of the cable.
        add(scene, disc(jack - float3(0, 0, 2.3), 0.62, 1.9, 0.12), CHROME);
    }

    // The cable falls in front of the cloth and leaves along the table.
    float3 jackAt = float3(toWorld(JACK), 0);
    float aroundCable = box(p - float3(-37, 15, 7.5), float3(13, 15.5, 6.5));
    if (aroundCable > 0.5) {
        add(scene, aroundCable, CABLE);
    } else {
        float cable = 1e3;
        float3 previous = jackAt + float3(0, 0, 4.0);
        [loop] for (int k = 1; k <= 12; ++k) {
            float t = k / 12.0;
            float3 a = jackAt + float3(0, 0, 4.0);
            float3 b = jackAt + float3(1.0, 1.5, 11.0);
            float3 d = float3(jackAt.x + 1.0, 2.62, 8.5);
            float3 e = float3(jackAt.x - 17, 2.62, 12.0);
            float s = 1 - t;
            float3 q = s * s * s * a + 3 * s * s * t * b + 3 * s * t * t * d + t * t * t * e;
            cable = min(cable, capsule(p, previous, q, 0.42, 0.42));
            previous = q;
        }
        add(scene, cable, CABLE);
    }

    // The name, in raised metal on the cloth.
    float2 onLogo = toPoints(p.xy) - float2(560 - 210, 560 - 66);
    if (abs(p.z) < 2 && all(onLogo > 0) && all(onLogo < float2(420, 130))) {
        float flat = logoDistance.SampleLevel(linearClamp, onLogo / float2(420, 130), 0) / SCALE;
        float2 w = float2(flat, abs(p.z + 0.45) - 0.18) + 0.05;
        float letters = min(max(w.x, w.y), 0) + length(max(w, 0)) - 0.05;
        add(scene, letters * 0.7, LOGO);
    }
}

#endif

#if defined(SCENE_CAB)

void addCabinet(inout float2 scene, float3 p) {
    // From the point (322, 222) to the point (798, 684).
    float3 centre = float3(0, 27.7, -14);
    float3 extent = float3(24.8, 24.0, 15.6);
    float bound = box(p - centre, extent + float3(1, 6, 3));
    if (bound > 3) {
        add(scene, bound - 1, TOLEX);
        return;
    }
    float shell = roundBox(p - centre, extent, 1.3);
    float2 openingHalf = float2(22.6, 21.8);
    float front = rect(p.xy - centre.xy, openingHalf);
    add(scene, max(shell, -max(front, -(p.z + 13))), TOLEX);
    add(scene, length(float2(front + 0.2, p.z + 0.1)) - 0.24, PIPING);

    // The board that holds the speaker, and its round hole.
    float3 s = p - float3(toWorld(SPEAKER), 0);
    float r = length(s.xy);
    float outer = 15.6;
    add(scene, max(abs(p.z + 1.6) - 0.5, max(front, -(r - 14.6))), CLOTH);

    // The frame, its eight screws, the surround and its two waves, the cone, the dome.
    float ring = length(max(float2(abs(r - 15.0) - 0.75, abs(s.z + 1.0) - 0.18), 0)) - 0.12;
    add(scene, ring, BLACK_METAL);
    float angle = atan2(s.y, s.x);
    float step = 2 * PI / 8;
    float local = angle - step * round(angle / step);
    float3 screw = float3(r * cos(local) - 15.05, r * sin(local), s.z + 0.74);
    add(scene, disc(screw, 0.42, 0.14, 0.08), CHROME);

    float cone = CONE_RADIUS / SCALE;
    float waves = -1.25 + 0.28 * cos((r - cone) / (14.4 - cone) * 4 * PI);
    if (r < 15)
        add(scene, max(max(abs(s.z - waves) * 0.6 - 0.06, r - 14.5), cone - r), SURROUND);
    // Deeper towards the centre, with the faint circles pressed in the paper.
    float depth = -1.0 - 0.60 * (cone - r) +
                  0.045 * smoothstep(0.45, 0.6, r / cone) * cos(r * 5.2);
    if (r < 13.5)
        add(scene, max(abs(s.z - depth) * 0.75 - 0.06, r - cone - 0.05), CONE);
    float3 dome = s - float3(0, 0, -8.9);
    add(scene, max(length(dome) - 5.2, r - 4.1), DUST_CAP);

    // The name, half the size of that of the amplifier.
    float2 onLogo = 2 * (toPoints(p.xy) - float2(560 - 105, 634 - 33));
    if (abs(p.z) < 2.5 && all(onLogo > 0) && all(onLogo < float2(420, 130))) {
        float flat = logoDistance.SampleLevel(linearClamp, onLogo / float2(420, 130), 0) / SCALE / 2;
        float2 w = float2(flat, abs(p.z + 0.85) - 0.18) + 0.05;
        add(scene, (min(max(w.x, w.y), 0) + length(max(w, 0)) - 0.05) * 0.7, LOGO);
    }

    // Chrome corners.
    float3 c = float3(abs(p.x), abs(p.y - centre.y), p.z - 1.6);
    float sphereCut = length(c - float3(24.8, 24.0, 0) - float3(0.9, 0.9, 0.6)) - 4.6;
    float cap = max(max(roundBox(p - centre, extent + 0.13, 1.4), -shell), sphereCut);
    add(scene, max(cap, -max(front - 0.2, -(p.z + 4))), CHROME);
}

#endif

#if defined(SCENE_RACK)

static const float echoKnobX[4] = {ECHO_KNOB_X};
static const float echoKnobY[2] = {ECHO_KNOB_Y};
static const float faderX[5] = {FADER_X};
static const float vuMeter[4] = {VU_METER};
static const float echoDisplay[4] = {ECHO_DISPLAY};
static const float reverbDisplay[4] = {REVERB_DISPLAY};

void addWindow(inout float2 scene, float3 p, float4 edges, float material) {
    float2 low = toWorld(edges.xw);
    float2 high = toWorld(edges.zy);
    float2 middle = (low + high) / 2;
    float2 extent = (high - low) / 2;
    float frame = rect(p.xy - middle, extent - 0.25) - 0.25;
    // A bezel, then the picture behind its glass.
    float bezel = max(abs(frame - 0.10) - 0.13, abs(p.z) - 0.16) - 0.04;
    add(scene, bezel, BLACK_METAL);
    add(scene, max(frame, abs(p.z + 0.1) - 0.12), material);
}

void addButton(inout float2 scene, float2 position, float3 p) {
    float3 q = p - float3(toWorld(position), 0);
    float extent = BUTTON_HALF / SCALE;
    float frame = rect(q.xy, extent - 0.1) - 0.1;
    add(scene, max(abs(frame - 0.05) - 0.10, abs(q.z - 0.12) - 0.14) - 0.03, CHROME);
    float cap = roundBox(q - float3(0, 0, 0.3), float3(extent - 0.10, extent - 0.10, 0.34), 0.14);
    // Slightly hollow, for the finger.
    cap = max(cap, -(length(q - float3(0, 0, 6.55)) - 6.0));
    add(scene, cap, BUTTON);
}

void addRack(inout float2 scene, float3 p) {
    // From the point (52, 166) to the point (1068, 690).
    float bound = box(p - float3(0, 14.6, -8), float3(26.6, 13.6, 11));
    if (bound > 2) {
        add(scene, bound - 0.5, CHEEK);
        return;
    }
    // Two wooden cheeks and a wooden back.
    float3 side = float3(abs(p.x) - 25.2, p.y - 14.55, p.z + 7.6);
    add(scene, roundBox(side, float3(0.52, 13.1, 9.2), 0.18), CHEEK);
    add(scene, roundBox(p - float3(0, 27.35, -8.2), float3(25.0, 0.42, 8.6), 0.12), CHEEK);

    // The echo from 184 to 474, the reverb from 484 to 676.
    add(scene, roundBox(p - float3(0, 19.55, -4.2), float3(24.5, 7.25, 4.2), 0.10), ECHO_PANEL);
    add(scene, roundBox(p - float3(0, 7.0, -4.2), float3(24.5, 4.80, 4.2), 0.10), REVERB_PANEL);
    add(scene, box(p - float3(0, 14.5, -6), float3(24.6, 13, 4)), HOLE);
    if (p.z < -1.5)
        return;

    // Screws in the corners of each panel.
    float3 screw = float3(abs(p.x) - 23.8, p.y > 12.05 ? abs(p.y - 19.55) - 6.55
                                                       : abs(p.y - 7.0) - 4.1, p.z);
    float slot = max(abs(screw.x) - 0.05, 0.05 - screw.z);
    add(scene, max(disc(screw, 0.28, 0.14, 0.06), -slot), CHROME);

    addWindow(scene, p, float4(vuMeter[0], vuMeter[1], vuMeter[2], vuMeter[3]), DIAL);
    addWindow(scene, p, float4(echoDisplay[0], echoDisplay[1], echoDisplay[2], echoDisplay[3]),
              GLASS);
    addWindow(scene, p,
              float4(reverbDisplay[0], reverbDisplay[1], reverbDisplay[2], reverbDisplay[3]), GLASS);

    float3 nearest = 1e3;
    [loop] for (int i = 0; i < 4; ++i)
        [loop] for (int j = 0; j < 2; ++j) {
            float3 q = p - float3(toWorld(float2(echoKnobX[i], echoKnobY[j])), 0);
            if (dot(q.xy, q.xy) < dot(nearest.xy, nearest.xy))
                nearest = q;
        }
    addKnob(scene, nearest, SMALL_KNOB_RADIUS / SCALE);
    addKnob(scene, p - float3(toWorld(ECHO_MODE), 0), SELECTOR_RADIUS / SCALE);
    addKnob(scene, p - float3(toWorld(REVERB_MODE), 0), SELECTOR_RADIUS / SCALE);
    // The tempo switch lies on its side.
    float3 sync = p - float3(toWorld(ECHO_SYNC), 0);
    addSwitch(scene, float3(sync.y, sync.x, sync.z), isLit != 0, 0.62);

    addButton(scene, ECHO_TAP, p);
    addButton(scene, ECHO_POWER, p);
    addButton(scene, REVERB_POWER, p);

    // The slots of the faders.
    float3 slotAt = 1e3;
    [loop] for (int k = 0; k < 5; ++k) {
        float3 q = p - float3(toWorld(float2(faderX[k], (FADER_TOP + FADER_BOTTOM) / 2)), 0);
        if (abs(q.x) < abs(slotAt.x))
            slotAt = q;
    }
    float slotHalf = (FADER_BOTTOM - FADER_TOP) / 2 / SCALE + 0.35;
    add(scene, roundBox(slotAt, float3(0.17, slotHalf, 0.03), 0.02), HOLE);
}

#endif

#if defined(SCENE_PEDALS)

// The pedals lie on the floor and the camera looks down on them: z goes up, y away from the player.
// Their top is the plane z = 0.
static const float floorZ = -3.6;
static const float2 compressorKnobs[2] = {COMPRESSOR_KNOBS};
static const float2 overdriveKnobs[4] = {OVERDRIVE_KNOBS};
static const float2 fuzzKnobs[2] = {FUZZ_KNOBS};
static const float2 chorusKnobs[2] = {CHORUS_KNOBS};
static const float compressorEdges[4] = {COMPRESSOR};
static const float overdriveEdges[4] = {OVERDRIVE};
static const float chorusEdges[4] = {CHORUS};
static const float chorusFoot[4] = {CHORUS_FOOT};

/// A box from the floor to the plane z = 0. Returns its distance.
float pedalBox(float3 p, float edges[4], float r) {
    float2 low = toWorld(float2(edges[0], edges[3]));
    float2 high = toWorld(float2(edges[2], edges[1]));
    float3 centre = float3((low + high) / 2, floorZ / 2);
    return roundBox(p - centre, float3((high - low) / 2, -floorZ / 2 - 0.05), r);
}

/// A black plastic knob, fluted, with a flat top.
void addPlasticKnob(inout float2 scene, float3 p, float r, float height, bool hasSkirt) {
    float bound = length(p.xy) - 1.4 * r;
    if (bound > 0.6 || p.z > height + 1) {
        add(scene, max(bound, p.z - height - 0.4), KNOB_BODY);
        return;
    }
    float angle = atan2(p.y, p.x);
    float flutes = 0.035 * r * smoothstep(0.2, 0.9, abs(sin(9 * angle)));
    float body = disc(p - float3(0, 0, height / 2), r * (hasSkirt ? 0.80 : 1.0) - flutes,
                      height / 2, 0.10);
    // Its top is slightly hollow.
    body = max(body, -(length(p - float3(0, 0, height + 9 * r)) - 9.03 * r));
    add(scene, body * 0.85, KNOB_BODY);
    if (hasSkirt)
        add(scene, disc(p - float3(0, 0, 0.16), 1.06 * r, 0.16, 0.08), KNOB_BODY);
}

/// A footswitch: a washer, a nut, a threaded neck and a round button.
void addFootswitch(inout float2 scene, float3 p) {
    float bound = max(length(p.xy) - 1.3, p.z - 2.4);
    if (bound > 0.6) {
        add(scene, bound, CHROME);
        return;
    }
    add(scene, disc(p - float3(0, 0, 0.04), 1.02, 0.05, 0.02), CHROME);
    float2 q = abs(p.xy);
    float hexagon = max(q.x * 0.866 + q.y * 0.5, q.y) - 0.80;
    add(scene, max(hexagon, abs(p.z - 0.24) - 0.17) - 0.03, CHROME);
    float thread = 0.03 * abs(frac(p.z * 9) - 0.5);
    add(scene, disc(p - float3(0, 0, 0.75), 0.60 - thread, 0.42, 0.05), CHROME);
    // The button is a dome.
    float dome = max(length(p - float3(0, 0, 0.95)) - 0.92, length(p.xy) - 0.52);
    add(scene, max(dome, 1.0 - p.z), CHROME);
}

void addLed(inout float2 scene, float3 p) {
    add(scene, max(disc(p - float3(0, 0, 0.08), 0.34, 0.10, 0.05), -(length(p.xy) - 0.23)), CHROME);
    add(scene, max(length(p - float3(0, 0, 0.10)) - 0.23, -p.z), LED);
}

/// A jack in the side of a pedal and the plug in it. `way` points away from the pedal, on the floor.
void addPlug(inout float2 scene, float3 p, float2 position, float2 way) {
    float3 at = float3(toWorld(position), -1.9);
    float3 q = p - at;
    float along = dot(q.xy, way);
    float2 across = float2(dot(q.xy, float2(-way.y, way.x)), q.z);
    float r = length(across);
    float bound = max(r - 0.8, max(along - 3.0, -along - 0.6));
    if (bound > 0.8) {
        add(scene, bound, CHROME);
        return;
    }
    float2 d = abs(float2(r, along - 0.12)) - float2(0.70, 0.14);
    add(scene, length(max(d, 0)) + min(max(d.x, d.y), 0) - 0.03, CHROME);
    d = abs(float2(r, along - 0.95)) - float2(0.50, 0.72) + 0.08;
    add(scene, length(max(d, 0)) + min(max(d.x, d.y), 0) - 0.08, CHROME);
    d = abs(float2(r, along - 2.05)) - float2(0.36 - 0.05 * abs(sin(9 * along)), 0.50) + 0.08;
    add(scene, (length(max(d, 0)) + min(max(d.x, d.y), 0) - 0.08) * 0.9, RUBBER);
}

/// A flat plug, for the narrow gaps: the cable leaves it sideways.
void addFlatPlug(inout float2 scene, float3 p, float2 position, float2 way) {
    float3 q = p - float3(toWorld(position), -1.9);
    float bound = box(q - float3(way * 1.0, 0), float3(1.4, 1.4, 0.8));
    if (bound > 0.8) {
        add(scene, bound, CHROME);
        return;
    }
    float along = dot(q.xy, way);
    float r = length(float2(dot(q.xy, float2(-way.y, way.x)), q.z));
    float2 d = abs(float2(r, along - 0.12)) - float2(0.70, 0.14);
    add(scene, length(max(d, 0)) + min(max(d.x, d.y), 0) - 0.03, CHROME);
    // Slightly domed: a flat one would mirror a single lamp from edge to edge.
    float3 cap = q - float3(way * 1.15, 0);
    add(scene, max(disc(cap, 0.86, 0.46, 0.12), length(cap + float3(0, 0, 1.14)) - 1.6), CHROME);
    // The way out for the cable, away from the player.
    float3 neck = q - float3(way * 1.15 + float2(0, 1.0), 0);
    add(scene, capsule(neck, float3(0, -0.2, 0), float3(0, 0.45, 0), 0.38, 0.34), RUBBER);
}

/// A cable that lies on the floor, along a Bezier curve given in points. It rises to the plugs at
/// both ends.
void addPatch(inout float2 scene, float3 p, float2 a, float2 b, float2 c, float2 d) {
    float2 low = toWorld(float2(min(min(a.x, b.x), min(c.x, d.x)), max(max(a.y, b.y), max(c.y, d.y))));
    float2 high = toWorld(float2(max(max(a.x, b.x), max(c.x, d.x)), min(min(a.y, b.y), min(c.y, d.y))));
    float3 centre = float3((low + high) / 2, -2.4);
    float bound = box(p - centre, float3((high - low) / 2 + 0.4, 1.2));
    if (bound > 0.7) {
        add(scene, bound, PATCH_CABLE);
        return;
    }
    float nearest = 1e3;
    float3 previous = 0;
    [loop] for (int i = 0; i <= 18; ++i) {
        float t = i / 18.0;
        float s = 1 - t;
        float2 flat = s * s * s * a + 3 * s * s * t * b + 3 * s * t * t * c + t * t * t * d;
        float height = lerp(-1.9, floorZ + 0.31, smoothstep(0, 0.22, t) * smoothstep(0, 0.22, s));
        float3 here = float3(toWorld(flat), height);
        if (i > 0)
            nearest = min(nearest, capsule(p, previous, here, 0.30, 0.30));
        previous = here;
    }
    add(scene, nearest, PATCH_CABLE);
}

void addPedals(inout float2 scene, float3 p) {
    add(scene, p.z - floorZ, FLOOR);
    if (p.z > 3.4) {
        scene.x = min(scene.x, p.z - 2.6);
        return;
    }

    // The little red box.
    float body = pedalBox(p, compressorEdges, 0.42);
    add(scene, body, RED_PAINT);
    if (body < 3) {
        [loop] for (int i = 0; i < 2; ++i)
            addPlasticKnob(scene, p - float3(toWorld(compressorKnobs[i]), 0),
                           COMPRESSOR_KNOB_RADIUS / SCALE, 1.35, false);
        addLed(scene, p - float3(toWorld(COMPRESSOR_LED), 0));
        addFootswitch(scene, p - float3(toWorld(COMPRESSOR_FOOT), 0));
    } else {
        scene.x = min(scene.x, body - 2.2);
    }

    // The silver one, wider than it is high.
    body = pedalBox(p, overdriveEdges, 0.38);
    add(scene, body, SILVER_PAINT);
    if (body < 3) {
        float3 nearest = 1e3;
        [loop] for (int j = 0; j < 4; ++j) {
            float3 q = p - float3(toWorld(overdriveKnobs[j]), 0);
            if (abs(q.x) < abs(nearest.x))
                nearest = q;
        }
        addKnob(scene, nearest, OVERDRIVE_KNOB_RADIUS / SCALE);
        // Its switch lies on its side, with a red tip.
        float3 lever = p - float3(toWorld(OVERDRIVE_SWITCH), 0);
        float side = isLit != 0 ? 1 : -1;
        add(scene, disc(lever - float3(0, 0, 0.10), 0.46, 0.12, 0.05), CHROME);
        add(scene, capsule(lever, float3(0, 0, 0.2), float3(side * 0.42, 0, 0.95), 0.13, 0.17), CHROME);
        add(scene, capsule(lever, float3(side * 0.34, 0, 0.80), float3(side * 0.58, 0, 1.22), 0.22, 0.26),
            RED_TIP);
        addLed(scene, p - float3(toWorld(OVERDRIVE_LED), 0));
        addFootswitch(scene, p - float3(toWorld(OVERDRIVE_FOOT), 0));
    } else {
        scene.x = min(scene.x, body - 2.2);
    }

    // The round one: the foot of a microphone stand, as the story goes.
    float3 f = p - float3(toWorld(FUZZ), 0);
    float radius = FUZZ_RADIUS / SCALE;
    float edge = length(f.xy);
    float slope = radius - 0.10 + 0.16 * saturate(-f.z);
    float2 d = float2(edge - slope, abs(f.z - floorZ / 2) + floorZ / 2) + 0.55;
    float plate = min(max(d.x, d.y), 0) + length(max(d, 0)) - 0.55;
    // A step around the edge.
    plate = max(plate, -max(abs(edge - (radius - 1.05)) - 0.05, -f.z - 0.05));
    add(scene, plate * 0.9, TEAL_PAINT);
    if (plate < 3) {
        [loop] for (int k = 0; k < 2; ++k)
            addPlasticKnob(scene, p - float3(toWorld(fuzzKnobs[k]), 0), FUZZ_KNOB_RADIUS / SCALE, 1.55,
                           true);
        addLed(scene, p - float3(toWorld(FUZZ_LED), 0));
        addFootswitch(scene, p - float3(toWorld(FUZZ_FOOT), 0));
    } else {
        scene.x = min(scene.x, plate - 2.2);
    }

    // The blue compact: its lower half is a pedal covered with rubber, held by a screw.
    body = pedalBox(p, chorusEdges, 0.35);
    if (body < 1) {
        float hinge = toWorld(float2(0, chorusFoot[1] - 8)).y;
        body = max(body, -max(abs(p.y - hinge) - 0.05, -p.z - 0.12));
    }
    add(scene, body, BLUE_PAINT);
    if (body < 3) {
        [loop] for (int m = 0; m < 2; ++m)
            addPlasticKnob(scene, p - float3(toWorld(chorusKnobs[m]), 0), CHORUS_KNOB_RADIUS / SCALE,
                           1.0, false);
        addLed(scene, p - float3(toWorld(CHORUS_LED), 0));
        float2 low = toWorld(float2(chorusFoot[0], chorusFoot[3]));
        float2 high = toWorld(float2(chorusFoot[2], chorusFoot[1]));
        float3 pad = p - float3((low + high) / 2, 0);
        add(scene, roundBox(pad, float3((high - low) / 2, 0.14), 0.10), PAD);
        float3 screw = p - float3(toWorld(float2(985, 410)), 0);
        float knurl = 0.02 * abs(sin(16 * atan2(screw.y, screw.x)));
        add(scene, disc(screw - float3(0, 0, 0.20), 0.40 - knurl, 0.24, 0.05), BLACK_METAL);
    } else {
        scene.x = min(scene.x, body - 2.2);
    }

    // From the guitar to the amplifier.
    float2 toLeft = float2(-1, 0), toRight = float2(1, 0), away = float2(0, 1);
    float2 slantLeft = normalize(float2(-0.57, 0.82)), slantRight = normalize(float2(0.57, 0.82));
    float2 fuzzIn = FUZZ + FUZZ_RADIUS * float2(slantLeft.x, -slantLeft.y);
    float2 fuzzOut = FUZZ + FUZZ_RADIUS * float2(slantRight.x, -slantRight.y);
    addPlug(scene, p, float2(compressorEdges[0], 412), toLeft);
    addFlatPlug(scene, p, float2(compressorEdges[2], 412), toRight);
    addPlug(scene, p, float2(290, overdriveEdges[1]), away);
    addPlug(scene, p, float2(450, overdriveEdges[1]), away);
    addPlug(scene, p, fuzzIn, slantLeft);
    addPlug(scene, p, fuzzOut, slantRight);
    addFlatPlug(scene, p, float2(chorusEdges[0], 384), toLeft);
    addPlug(scene, p, float2(chorusEdges[2], 384), toRight);

    float reach = 2.5 * SCALE;
    float2 inEnd = fuzzIn + reach * float2(slantLeft.x, -slantLeft.y);
    float2 outEnd = fuzzOut + reach * float2(slantRight.x, -slantRight.y);
    addPatch(scene, p, float2(-120, 560), float2(-60, 560), float2(-90, 412),
             float2(compressorEdges[0] - reach, 412));
    float2 compressorOut = float2(compressorEdges[2] + 1.15 * SCALE, 412 - 1.35 * SCALE);
    float2 chorusIn = float2(chorusEdges[0] - 1.15 * SCALE, 384 - 1.35 * SCALE);
    addPatch(scene, p, compressorOut, compressorOut + float2(0, -170), float2(290, 140),
             float2(290, overdriveEdges[1] - reach));
    addPatch(scene, p, float2(450, overdriveEdges[1] - reach), float2(450, 170), float2(536, 150), inEnd);
    addPatch(scene, p, outEnd, outEnd + float2(45, -70), chorusIn + float2(0, -150), chorusIn);
    addPatch(scene, p, float2(chorusEdges[2] + reach, 384), float2(1180, 384), float2(1180, 300),
             float2(1240, 260));
}

#endif

#if defined(SCENE_MICROPHONE)

// A dynamic microphone. The tip of its grille is at the point (70, 80) of the picture.
void addMicrophone(inout float2 scene, float3 p) {
    float3 tip = float3(float2(70 - 560, 720 - 80) / SCALE, 0);
    float3 axis = normalize(float3(0.52, -0.72, 0.46));
    float3 q = p - tip;
    float along = dot(q, axis);
    float3 away = q - along * axis;
    float r = length(away);
    float2 at = float2(r, along);

    float2 d = abs(float2(r, along - 1.35)) - float2(1.52, 1.35) + 0.25;
    float grille = min(max(d.x, d.y), 0) + length(max(d, 0)) - 0.25;
    add(scene, grille, MESH);
    d = abs(float2(r, along - 2.95)) - float2(1.62, 0.30) + 0.1;
    add(scene, min(max(d.x, d.y), 0) + length(max(d, 0)) - 0.1, CHROME);
    float radius = lerp(1.55, 1.12, smoothstep(3.2, 15.0, along));
    d = abs(float2(r - (radius - 1.55), along - 9.3)) - float2(1.55, 6.1) + 0.15;
    add(scene, (min(max(d.x, d.y), 0) + length(max(d, 0)) - 0.15) * 0.9, BLACK_METAL);
    d = abs(float2(r, along - 15.8)) - float2(1.02, 0.8) + 0.1;
    add(scene, min(max(d.x, d.y), 0) + length(max(d, 0)) - 0.1, CHROME);

    // Its cable leaves downwards.
    float3 end = tip + 16.4 * axis;
    float3 bend = end + float3(2.0, -3.4, 1.0);
    add(scene, capsule(p, end, bend, 0.38, 0.38), CABLE);
    add(scene, capsule(p, bend, bend + float3(0.4, -20, 0), 0.38, 0.38), CABLE);
}

#endif

#if defined(SCENE_FADER)

void addFader(inout float2 scene, float3 p) {
    float3 q = p - float3(float2(24 - 560, 720 - 16) / SCALE, 0.45);
    float cap = roundBox(q, float3(0.86, 0.50, 0.42), 0.10);
    // Hollow across, with a line for the eye.
    cap = max(cap, -(length(q.yz - float2(0, 1.55)) - 1.30));
    add(scene, cap, FADER_CAP);
}

#endif

float2 map(float3 p) {
    float2 scene = float2(1e4, 0);
#if defined(SCENE_AMP)
    addRoom(scene, p);
    addAmplifier(scene, p);
#elif defined(SCENE_CAB)
    addRoom(scene, p);
    addCabinet(scene, p);
#elif defined(SCENE_RACK)
    addRoom(scene, p);
    addRack(scene, p);
#elif defined(SCENE_PEDALS)
    addPedals(scene, p);
#elif defined(SCENE_MICROPHONE)
    addMicrophone(scene, p);
#elif defined(SCENE_FADER)
    addFader(scene, p);
#endif
    return scene;
}

// ------------------------------------------------------------------------------------------------
// Light.

struct Lamp {
    float3 centre;
    float3 across; // half the width
    float3 up;     // half the height
    float3 colour;
};

#define LAMP_COUNT 3
static const Lamp lamps[LAMP_COUNT] = {
    // A large soft box, warm, above and to the left of the camera.
    {float3(-95, 105, 190), float3(46, 0, 30), float3(-14, 40, -20), float3(1.0, 0.87, 0.72) * 15.0},
    // A narrow one on the right, colder, for the edges of the metal.
    {float3(125, 62, 62), float3(10, 0, -18), float3(0, 42, 0), float3(0.55, 0.74, 1.0) * 9.0},
#if defined(SCENE_PEDALS)
    // A blue light above the picture, for the edges of the pedals.
    {float3(0, 42, 13), float3(34, 0, 0), float3(0, 3, 5), float3(0.06, 0.26, 1.0) * 34.0},
#else
    // Two warm pools of light on the wall, behind the gear.
    {float3(0, 128, -50), float3(85, 0, 0), float3(0, 0, 7), float3(1.0, 0.72, 0.44) * 13.0},
#endif
};

/// The dark studio behind the camera, which the metal reflects.
float3 surroundings(float3 direction) {
    float3 light = lerp(float3(0.035, 0.030, 0.028), float3(0.13, 0.113, 0.10),
                        saturate(direction.y * 0.7 + 0.45));
    // A tall window and a ceiling lamp, far away.
    float2 at = direction.xy / max(direction.z, 0.05);
    if (direction.z > 0.05) {
        float window = smoothstep(0.16, 0.0, rect(at - float2(-0.34, 0.16), float2(0.20, 0.26)));
        float strip = smoothstep(0.10, 0.0, rect(at - float2(0.52, 0.02), float2(0.07, 0.60)));
        float screen = smoothstep(0.35, 0.0, rect(at - float2(0.10, 0.95), float2(0.70, 0.16)));
        // The floor of the studio, lit, just under the horizon.
        float ground = smoothstep(0.02, -0.12, at.y) * smoothstep(-0.75, -0.30, at.y) *
                       smoothstep(0.9, 0.1, abs(at.x + 0.1));
        light += ground * float3(1.0, 0.90, 0.80) * 0.75;
        light += window * float3(1.0, 0.92, 0.82) * 3.0 + strip * float3(0.62, 0.80, 1.0) * 1.6 +
                 screen * float3(1.0, 0.93, 0.85) * 1.5;
    }
    return light;
}

struct Surface {
    float3 position;
    float3 normal;
    float3 flat; // without the relief of the material
    float3 colour;
    float3 glow;
    float roughness;
    float metal;
    float shine; // of a varnish over the colour
};

float3 slopeOf(float3 p, float e) {
    // Four points of a tetrahedron. A loop keeps the compiler from copying the scene four times.
    float3 n = 0;
    [loop] for (int i = 0; i < 4; ++i) {
        float3 k = 0.5773 * (2 * float3((((i + 3) >> 1) & 1), ((i >> 1) & 1), (i & 1)) - 1);
        n += k * map(p + e * k).x;
    }
    return normalize(n);
}

bool trace(float3 origin, float3 direction, float farthest, out float3 position, out float material) {
    float t = 0;
    material = 0;
    position = origin;
    [loop] for (int i = 0; i < 260; ++i) {
        position = origin + t * direction;
        float2 hit = map(position);
        if (hit.x < 0.0012 + 0.000008 * t) {
            material = hit.y;
            return true;
        }
        t += hit.x * 0.92;
        if (t > farthest)
            return false;
    }
    return false;
}

float gaussian() {
    float2 u = random2();
    return sqrt(-2 * log(max(u.x, 1e-6))) * cos(2 * PI * u.y);
}

float woodHeight(float3 p) { return fractal(p * float3(0.8, 7, 7)); }

// Colours along the grain of a board. `p.x` runs with the grain.
float3 wood(float3 p, float3 dark, float3 pale, float board) {
    float3 q = p + float3(17 * board, 5 * board, 3 * board);
    float wave = fractal(q * float3(0.045, 0.35, 0.35));
    float rings = frac(6 * wave + 0.10 * fractal(q * float3(0.2, 3, 3)));
    rings = smoothstep(0.0, 0.5, rings) * smoothstep(1.0, 0.72, rings);
    float fibre = fractal(q * float3(0.5, 14, 14));
    float3 colour = lerp(dark, pale, 0.25 + 0.55 * rings * fibre + 0.25 * (fibre - 0.5));
    return colour * (0.82 + 0.36 * hash(float3(board, 3, 7)));
}

float inkAt(float3 p) {
    float2 at = toPoints(p.xy) / float2(1120, 720);
    return inkMask.SampleLevel(linearClamp, at, 0);
}

Surface describe(float3 p, float material, float3 view) {
    Surface s;
    s.position = p;
    s.normal = slopeOf(p, 0.004);
    s.flat = s.normal;
    s.colour = 0.5;
    s.glow = 0;
    s.roughness = 0.5;
    s.metal = 0;
    s.shine = 0;
    int id = (int)floor(material);
    float3 n = s.normal;

    if (id == TABLE) {
        float board = floor((p.z + 200) / 13);
        float edge = abs(frac((p.z + 200) / 13) - 0.5);
        s.colour = wood(p, float3(0.045, 0.018, 0.008), float3(0.30, 0.135, 0.060), board);
        s.colour *= smoothstep(0.5, 0.492, edge) * 0.92 + 0.08;
        s.roughness = 0.17 + 0.20 * fractal(p * float3(0.4, 1, 2.4));
        s.shine = 0.04;
        s.normal = normalize(n + 0.012 * float3(gaussian(), 0, gaussian()));
    } else if (id == BLOCKS) {
        float2 block = blockAt(p.xy);
        float board = 7 * block.x + 13 * block.y;
        s.colour = wood(float3(p.y, p.x, p.z), float3(0.040, 0.016, 0.008),
                        float3(0.34, 0.155, 0.070), board);
        s.roughness = 0.38;
        s.shine = 0.04;
    } else if (id == GLOW) {
        // Seen in the hollows, whose lamp lies at the bottom, and between some of the blocks.
        s.colour = 0.012;
        float2 block = blockAt(p.xy);
        float height = saturate(0.5 + p.y / blockSize - block.y);
        // The same along a row: two hollows side by side are one.
        float lamp = (0.10 + 0.56 * pow(1 - height, 2.2)) * (0.6 + 0.4 * hash(float3(block.y, 12, 5)));
        float behind = 0.42 * smoothstep(0.40, 0.75, noise(float3(p.xy * 0.045 + 7, 3)));
        s.glow = float3(1.0, 0.43, 0.13) * (isHollow(block) ? lamp : behind);
    } else if (id == TOLEX || id == LEATHER) {
        float size = id == TOLEX ? 5.2 : 9.0;
        float e = 0.012;
        float2 here = cells(p * size);
        float grain = smoothstep(0.0, 0.32, here.y - here.x);
        float3 slope = 0;
        [loop] for (int axis = 0; axis < 3; ++axis) {
            float3 way = float3(axis == 0, axis == 1, axis == 2);
            float2 there = cells((p + e * way) * size);
            slope += way * (smoothstep(0.0, 0.32, there.y - there.x) - grain);
        }
        s.normal = normalize(n - (id == TOLEX ? 0.34 : 0.22) * (slope - dot(slope, n) * n));
        s.colour = (id == TOLEX ? float3(0.020, 0.022, 0.027) : float3(0.022, 0.018, 0.016)) *
                   (0.35 + 0.65 * grain);
        s.roughness = 0.36;
        s.shine = 0.045;
    } else if (id == PANEL) {
        // Charcoal, brushed from side to side, with silver lettering.
        float ink = n.z > 0.5 ? inkAt(p) : 0;
        s.colour = lerp(float3(0.036, 0.039, 0.045), float3(0.80, 0.82, 0.84), ink);
        s.roughness = lerp(0.34, 0.5, ink);
        s.metal = 0.10 * (1 - ink);
        s.shine = 0.045;
        float brush = noise(float3(p.x * 0.6, p.y * 90, 1)) - 0.5;
        s.normal = normalize(n + float3(0, 0.05 * brush + 0.05 * gaussian(), 0) * (1 - ink));
    } else if (id == CLOTH) {
        // Black and silver threads, over and under.
        float2 weave = p.xy / 0.20;
        float2 cell = floor(weave);
        float2 f = weave - cell - 0.5;
        bool isOver = frac((cell.x + cell.y) / 2) < 0.25;
        float across = isOver ? f.x : f.y;
        float along = isOver ? f.y : f.x;
        float thread = sqrt(saturate(1 - 4 * across * across));
        // One vertical thread in three shines, and a few flecks anywhere.
        bool isSilver = (isOver && frac(cell.x / 3) < 0.2) || hash(float3(cell, 9)) > 0.985;
        float3 dark = float3(0.020, 0.022, 0.027);
        s.colour = isSilver ? float3(0.30, 0.32, 0.35) : dark;
        s.colour *= 0.15 + 0.85 * thread * (1 - 1.2 * along * along);
        s.metal = isSilver ? 0.75 : 0;
        s.roughness = isSilver ? 0.33 : 0.8;
        float3 tilt = isOver ? float3(1.6 * across, 0.9 * along, 0) : float3(0.9 * along, 1.6 * across, 0);
        s.normal = normalize(n + tilt);
    } else if (id == PIPING) {
        s.colour = float3(0.70, 0.72, 0.75);
        s.roughness = 0.28;
        s.metal = 0.5;
        s.shine = 0.04;
    } else if (id == CHROME) {
        s.colour = float3(0.80, 0.81, 0.83);
        s.metal = 1;
        s.roughness = 0.09;
    } else if (id == TURNED) {
#if defined(SCENE_AMP)
        float2 centre = 1e3;
        [loop] for (int i = 0; i < KNOBS; ++i) {
            float2 c = toWorld(float2(knobX[i], KNOB_Y));
            if (length(p.xy - c) < length(p.xy - centre))
                centre = c;
        }
#elif defined(SCENE_RACK)
        float2 centre = toWorld(ECHO_MODE);
        if (length(p.xy - toWorld(REVERB_MODE)) < length(p.xy - centre))
            centre = toWorld(REVERB_MODE);
        [loop] for (int i = 0; i < 4; ++i)
            [loop] for (int j = 0; j < 2; ++j) {
                float2 c = toWorld(float2(echoKnobX[i], echoKnobY[j]));
                if (length(p.xy - c) < length(p.xy - centre))
                    centre = c;
            }
#elif defined(SCENE_PEDALS)
        float2 centre = 1e3;
        [loop] for (int i = 0; i < 4; ++i) {
            float2 c = toWorld(overdriveKnobs[i]);
            if (length(p.xy - c) < length(p.xy - centre))
                centre = c;
        }
#else
        float2 centre = 0;
#endif
        // Fine grooves around the axis spread the light along the radius: the bright cones that
        // turned metal shows.
        float2 radial = p.xy - centre;
        float r = max(length(radial), 1e-3);
        radial /= r;
        float groove = 0.15 * gaussian() + 0.03 * sin(r * 130);
        s.normal = normalize(n + float3(radial * groove, 0));
        s.colour = float3(0.74, 0.75, 0.77);
        s.metal = 1;
        s.roughness = 0.16;
    } else if (id == KNOB_BODY) {
        s.colour = 0.012;
        s.roughness = 0.32;
        s.shine = 0.05;
#if defined(SCENE_PEDALS)
        // Matt plastic, that shows its shape from above.
        s.colour = 0.024;
        s.roughness = 0.42;
#endif
    } else if (id == RUBBER || id == HOLE) {
        s.colour = id == HOLE ? 0.004 : 0.015;
        s.roughness = 0.75;
        s.shine = 0.02;
    } else if (id == CABLE) {
        s.colour = 0.014;
        s.roughness = 0.42;
        s.shine = 0.04;
    } else if (id == JEWEL) {
        s.colour = float3(0.05, 0.16, 0.34);
        s.roughness = 0.08;
        s.shine = 0.08;
        if (isLit != 0) {
            float middle = saturate(dot(n, float3(0, 0, 1)));
            s.glow = lerp(float3(0.06, 0.30, 1.0) * 1.6, float3(0.62, 0.86, 1.0) * 5.0,
                          pow(middle, 3));
        }
    } else if (id == LOGO) {
        s.colour = float3(0.88, 0.89, 0.91);
        s.metal = 1;
        s.roughness = 0.34;
    } else if (id == CONE) {
        // Dark paper, its fibres in every direction.
        float fibre = fractal(p * 9);
        s.colour = float3(0.062, 0.058, 0.055) * (0.65 + 0.7 * fibre);
        s.roughness = 0.62;
        s.shine = 0.03;
        s.normal = normalize(n + 0.10 * (float3(noise(p * 9), noise(p * 9 + 7), 0.5) - 0.5));
    } else if (id == SURROUND) {
        s.colour = 0.020;
        s.roughness = 0.5;
        s.shine = 0.035;
    } else if (id == DUST_CAP) {
        s.colour = float3(0.055, 0.053, 0.052) * (0.8 + 0.4 * fractal(p * 14));
        s.roughness = 0.40;
        s.shine = 0.04;
    } else if (id == BAFFLE) {
        s.colour = float3(0.017, 0.018, 0.020) * (0.8 + 0.4 * fractal(p * 6));
        s.roughness = 0.7;
        s.shine = 0.02;
    } else if (id == ECHO_PANEL) {
        // Brushed aluminium, with dark lettering.
        float ink = n.z > 0.5 ? inkAt(p) : 0;
        float brush = 0.6 * noise(float3(p.x * 0.35, p.y * 26, 2)) +
                      0.4 * noise(float3(p.x * 0.9, p.y * 61, 7)) - 0.5;
        s.colour = lerp(float3(0.215, 0.225, 0.24) * (1 + 0.35 * brush), float3(0.008, 0.010, 0.016), ink);
        s.metal = 0.75 * (1 - ink);
        s.roughness = lerp(0.44, 0.7, ink);
        s.normal = normalize(n + float3(0, 0.06 * brush, 0) * (1 - ink));
    } else if (id == REVERB_PANEL) {
        // Midnight blue enamel, with silver lettering.
        float ink = n.z > 0.5 ? inkAt(p) : 0;
        s.colour = lerp(float3(0.012, 0.024, 0.060), float3(0.78, 0.81, 0.85), ink);
        s.roughness = 0.34;
        s.shine = 0.032;
        s.normal = normalize(n + 0.012 * (float3(noise(p * 40), noise(p * 40 + 9), 0.5) - 0.5));
    } else if (id == GLASS) {
        s.colour = float3(0.004, 0.007, 0.010);
        s.roughness = 0.22;
        s.shine = 0.022;
        s.glow = float3(0.001, 0.0035, 0.006);
    } else if (id == DIAL) {
        // Cream paper lit from below by two small bulbs.
#if defined(SCENE_RACK)
        float2 at = (toPoints(p.xy) - float2(vuMeter[0], vuMeter[1])) /
                    float2(vuMeter[2] - vuMeter[0], vuMeter[3] - vuMeter[1]);
        float light = exp(-3.2 * length((at - float2(0.22, 1.02)) * float2(1, 0.8))) +
                      exp(-3.2 * length((at - float2(0.78, 1.02)) * float2(1, 0.8)));
        s.colour = float3(0.50, 0.43, 0.29);
        s.glow = isLit != 0 ? float3(1.0, 0.70, 0.34) * (0.05 + 0.55 * light) : 0;
#endif
        s.roughness = 0.25;
        s.shine = 0.025;
    } else if (id == BUTTON) {
        s.colour = float3(0.10, 0.20, 0.34);
        s.roughness = 0.30;
        s.shine = 0.05;
        if (isLit != 0)
            s.glow = float3(0.18, 0.52, 1.0) * 1.15;
    } else if (id == CHEEK) {
        s.colour = wood(float3(p.y, p.z, p.x), float3(0.070, 0.028, 0.012),
                        float3(0.33, 0.155, 0.070), p.x > 0 ? 3 : 8);
        s.roughness = 0.30;
        s.shine = 0.045;
    } else if (id == MESH) {
        // Woven steel wire.
        float3 q = p * 8.5;
        float weave = abs(sin(q.x + q.y) * sin(q.y - q.z) * sin(q.x - q.z));
        s.colour = lerp(0.03, 0.46, smoothstep(0.0, 0.35, weave));
        s.metal = 1;
        s.roughness = 0.34;
        s.normal = normalize(n + 0.30 * float3(sin(q.x + q.y), sin(q.y - q.z), sin(q.x - q.z)));
    } else if (id == BLACK_METAL) {
        s.colour = 0.030;
        s.roughness = 0.36;
        s.shine = 0.05;
    } else if (id == FADER_CAP) {
        s.colour = float3(0.66, 0.68, 0.71);
        s.metal = 0.9;
        s.roughness = 0.26;
        float2 q = toPoints(p.xy) - float2(24, 16);
        if (abs(q.y) < 1.1 && abs(q.x) < 15) {
            s.colour = float3(0.02, 0.05, 0.12);
            s.metal = 0;
        }
        s.normal = normalize(n + float3(0.06 * gaussian(), 0, 0));
    }

#if defined(SCENE_PEDALS)
    else if (id == FLOOR) {
        // The walnut of the other pictures. It is warmer here, because no warm lamp shines on it and
        // the blue one is close.
        float board = floor((p.y + 100) / 6.4);
        float edge = abs(frac((p.y + 100) / 6.4) - 0.5);
        float3 q = float3(p.x + 37 * hash(float3(board, 1, 2)), p.y, 0);
        float end = abs(frac(q.x / 58) - 0.5);
        s.colour = wood(q, float3(0.045, 0.012, 0.002), float3(0.31, 0.100, 0.014),
                        board + 11 * floor(q.x / 58));
        s.colour *= (smoothstep(0.5, 0.488, edge) * 0.9 + 0.1) *
                    (smoothstep(0.5, 0.4985, end) * 0.9 + 0.1);
        s.roughness = 0.26 + 0.22 * fractal(p * float3(0.5, 2.0, 1));
        s.shine = 0.04;
        s.normal = normalize(n + 0.016 * float3(gaussian(), gaussian(), 0));
    } else if (id == RED_PAINT || id == SILVER_PAINT || id == TEAL_PAINT || id == BLUE_PAINT) {
        float ink = n.z > 0.5 ? inkAt(p) : 0;
        // Powder paint is grainy; the hammered one has small hollows.
        bool isHammered = id == TEAL_PAINT || id == SILVER_PAINT;
        float size = isHammered ? 7.5 : 34;
        float3 bump = float3(noise(p * size), noise(p * size + 9), 0.5) - 0.5;
        s.normal = normalize(n + (isHammered ? 0.15 : 0.045) * bump);
        float3 paint = id == RED_PAINT      ? float3(0.235, 0.010, 0.012)
                       : id == SILVER_PAINT ? float3(0.42, 0.43, 0.44)
                       : id == TEAL_PAINT   ? float3(0.006, 0.070, 0.077)
                                            : float3(0.105, 0.265, 0.460);
        float3 letters = id == RED_PAINT || id == TEAL_PAINT ? float3(0.92, 0.92, 0.89)
                                                             : float3(0.003, 0.004, 0.007);
        s.colour = lerp(paint * (0.92 + 0.16 * noise(p * size)), letters, ink);
        s.metal = isHammered ? 0.42 * (1 - ink) : 0;
        s.roughness = isHammered ? 0.34 : 0.30;
        s.shine = 0.045;
    } else if (id == PAD) {
        // Black rubber, with fine ribs for the shoe.
        s.colour = 0.018;
        s.roughness = 0.62;
        s.shine = 0.03;
        s.normal = normalize(n + float3(0, 0.22 * sin(p.y * 24), 0) + 0.04 * (hash3(floor(p * 30)) - 0.5));
    } else if (id == LED) {
        s.colour = float3(0.16, 0.008, 0.008);
        s.roughness = 0.10;
        s.shine = 0.06;
        if (isLit != 0)
            s.glow = float3(1.0, 0.040, 0.028) * 5.0 * (0.35 + 0.65 * saturate(n.z));
    } else if (id == RED_TIP) {
        s.colour = float3(0.50, 0.020, 0.018);
        s.roughness = 0.22;
        s.shine = 0.05;
    } else if (id == PATCH_CABLE) {
        // A woven jacket, black and grey.
        float weave = sin(p.x * 21 + p.y * 21) * sin(p.x * 21 - p.y * 21);
        s.colour = lerp(0.016, 0.085, smoothstep(0.1, 0.5, weave));
        s.roughness = 0.50;
        s.shine = 0.035;
    }
#endif

    if (dot(s.normal, view) < 0.02)
        s.normal = normalize(s.normal + (0.03 - dot(s.normal, view)) * view);
    return s;
}

// ------------------------------------------------------------------------------------------------
// Reflection: a rough mirror (GGX) over a matte base.

float distribution(float cosine, float a) {
    float d = cosine * cosine * (a * a - 1) + 1;
    return a * a / (PI * d * d);
}
float masking(float cosine, float a) {
    float k = a / 2;
    return cosine / (cosine * (1 - k) + k);
}
float3 mirrorColour(Surface s) { return lerp(s.shine.xxx, s.colour, s.metal); }
float3 fresnel(float3 base, float cosine) { return base + (1 - base) * pow(1 - saturate(cosine), 5); }

float3 reflectance(Surface s, float3 view, float3 light) {
    float nl = dot(s.normal, light);
    float nv = dot(s.normal, view);
    if (nl <= 0 || nv <= 0)
        return 0;
    float a = max(s.roughness * s.roughness, 0.004);
    float3 middle = normalize(view + light);
    float3 f = fresnel(mirrorColour(s), dot(view, middle));
    float mirror = distribution(dot(s.normal, middle), a) * masking(nl, a) * masking(nv, a) /
                   (4 * nl * nv);
    return ((1 - s.metal) * (1 - f) * s.colour / PI + f * mirror) * nl;
}

void basis(float3 n, out float3 t, out float3 b) {
    float s = n.z >= 0 ? 1 : -1;
    float a = -1 / (s + n.z);
    float c = n.x * n.y * a;
    t = float3(1 + s * n.x * n.x * a, s * c, -s * n.x);
    b = float3(c, s + n.y * n.y * a, -n.y);
}

float3 radiance(float3 origin, float3 direction, out float coverage) {
    float3 light = 0;
    float3 throughput = 1;
    coverage = 1;
    [loop] for (int bounce = 0; bounce < 6; ++bounce) {
        float3 position;
        float material;
        if (!trace(origin, direction, 700, position, material)) {
            if (bounce == 0)
                coverage = 0;
            else
                light += throughput * surroundings(direction);
            break;
        }
        float3 view = -direction;
        Surface s = describe(position, material, view);
        light += throughput * s.glow;
        float3 above = position + 0.006 * s.flat;

        // The lamps, seen directly.
        {
            int chosen = min((int)(random() * LAMP_COUNT), LAMP_COUNT - 1);
            Lamp lamp = lamps[chosen];
            float2 u = 2 * random2() - 1;
            float3 to = lamp.centre + u.x * lamp.across + u.y * lamp.up - above;
            float distance2 = dot(to, to);
            float far = sqrt(distance2);
            to /= far;
            float3 facing = cross(lamp.across, lamp.up);
            float area = 4 * length(facing);
            float cosine = abs(dot(normalize(facing), to));
            float3 share = reflectance(s, view, to);
            if (max(share.x, max(share.y, share.z)) > 0) {
                float3 ignored;
                float ignoredMaterial;
                if (!trace(above, to, far - 0.05, ignored, ignoredMaterial))
                    light += throughput * share *
                             min(lamp.colour * LAMP_COUNT * area * cosine / distance2, 40);
            }
        }

        // Onwards, in a direction that the surface favours.
        float3 f = fresnel(mirrorColour(s), dot(s.normal, view));
        float mirrorShare = clamp(max(f.x, max(f.y, f.z)), 0.08, 1);
        if (s.metal > 0.95)
            mirrorShare = 1;
        float3 t, b;
        basis(s.normal, t, b);
        float a = max(s.roughness * s.roughness, 0.004);
        float2 u = random2();
        if (random() < mirrorShare) {
            float cosine = sqrt((1 - u.x) / (1 + (a * a - 1) * u.x));
            float sine = sqrt(saturate(1 - cosine * cosine));
            float3 middle = normalize(t * sine * cos(2 * PI * u.y) + b * sine * sin(2 * PI * u.y) +
                                      s.normal * cosine);
            direction = reflect(-view, middle);
            float nl = dot(s.normal, direction);
            float nv = dot(s.normal, view);
            float nm = dot(s.normal, middle);
            float vm = dot(view, middle);
            if (nl <= 0 || nv <= 0 || vm <= 0)
                break;
            float3 weight = fresnel(mirrorColour(s), vm) * masking(nl, a) * masking(nv, a) * vm /
                            max(nv * nm, 1e-4);
            throughput *= min(weight / mirrorShare, 8);
        } else {
            float r = sqrt(u.x);
            direction = normalize(t * r * cos(2 * PI * u.y) + b * r * sin(2 * PI * u.y) +
                                  s.normal * sqrt(1 - u.x));
            throughput *= (1 - s.metal) * (1 - f) * s.colour / (1 - mirrorShare);
        }
        origin = above;

        // Paths that carry little light stop at random; the others carry theirs.
        float strength = max(throughput.x, max(throughput.y, throughput.z));
        if (bounce > 1) {
            if (random() > min(strength, 0.95))
                break;
            throughput /= min(strength, 0.95);
        }
    }
    return light;
}

[numthreads(8, 8, 1)] void main(uint3 id : SV_DispatchThreadID) {
    if (any(id.xy >= size))
        return;
    seed = (id.y * size.x + id.x) * 9781u + sampleIndex * 6271u + 26699u;
    nextRandom();
    nextRandom();

    // Straight ahead, from above, focused on the front of the gear.
    float2 jitter = random2() + random2() - 0.5; // a soft pixel, free of stairs
    float2 at = (id.xy + jitter) * pointsPerPixel;
#if defined(SCENE_MICROPHONE) || defined(SCENE_FADER)
    float2 target = float2(at.x - 560, 720 - at.y) / SCALE;
    float3 eye = float3(target.x * 0.0 - 45, 95, 260);
    float aperture = 0;
#else
    float2 target = toWorld(at);
    float3 eye = float3(0, SCENE_HEIGHT, 230);
    float aperture = 1.6;
#endif
    float2 u = random2();
    float2 lens = aperture * sqrt(u.x) * float2(cos(2 * PI * u.y), sin(2 * PI * u.y));
    float3 origin = eye + float3(lens, 0);
    float3 direction = normalize(float3(target, 0) - origin);

    float coverage;
    float3 light = radiance(origin, direction, coverage);
    if (any(isnan(light)) || any(isinf(light)))
        light = 0;
    // A rare path that carries far too much light would leave a white speck.
    light = min(light, 5);
#if !defined(SCENE_MICROPHONE) && !defined(SCENE_FADER)
    // Darker towards the edges, like any lens, and like any stage.
    float2 off = at / float2(1120, 720) - float2(0.5, 0.52);
    light *= 1 - 0.75 * saturate(dot(off * float2(1.0, 1.1), off * float2(1.0, 1.1)) * 2.0);
#endif
    sum[id.y * size.x + id.x] += float4(light, coverage);
}
