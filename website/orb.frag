precision highp float;

    varying vec2 vPos;

    uniform float uTime;
    uniform float uLevel;
    uniform float uAspect;
    uniform vec4 uEQ;      // band gains -1..1 (MUD, BOXY, BITE, AIR)
    uniform vec4 uEQF;     // band freq positions 0..1
    uniform vec4 uComp;    // squash, attackSlow, thrust, oldMode
    uniform vec4 uLim;     // drive, ceilingAmt, release, -
    uniform vec4 uVerb;    // mix, size, decay, damp
    uniform vec4 uDly;     // mix, time, feedback, pingpong
    uniform vec4 uCrush;   // bitsAmt, rateAmt, mix, -
    uniform vec4 uImg;     // width 0..2, xover, bassMono, -
    uniform vec4 uMaster;  // inTrim01, outTrim01, -, -
    uniform vec4 uOn1;     // eq, comp, lim, verb
    uniform vec4 uOn2;     // dly, crush, img, -
    uniform vec4 uRip[8];  // pole dir xyz, age
    uniform float uRipS[8];
    uniform float uSpin;   // accumulated rotation (personality-paced)
    uniform float uRadius; // orb radius (master in trim)
    uniform vec4 uCenter;  // orb position offset (wander/orbit/twitch/gravity)
    uniform vec4 uLife;    // heaviness, agitation, -, -
    uniform vec4 uGhostA;  // delay ghost offset xyz + alpha
    uniform vec4 uGhostB;
    uniform float uPalette; // 0 = CUE warm, 1 = HALFTIME ice blue

    mat3 rotY (float a)
    {
        float s = sin (a), c = cos (a);
        return mat3 (c, 0.0, -s,  0.0, 1.0, 0.0,  s, 0.0, c);
    }

    mat3 rotX (float a)
    {
        float s = sin (a), c = cos (a);
        return mat3 (1.0, 0.0, 0.0,  0.0, c, s,  0.0, -s, c);
    }

    float n3 (vec3 p)   { return sin (p.x) * sin (p.y) * sin (p.z); }

    float fbm (vec3 p)
    {
        return 0.60 * n3 (p)
             + 0.30 * n3 (p * 2.13 + 1.7)
             + 0.15 * n3 (p * 4.37 + 4.2);
    }

    // Deformation field: the whole rack lives in here.
    float disp (vec3 n, float t)
    {
        // BIT CRUSHER: sample-rate reduction gently steps the motion clock
        float rateHz = 24.0 - 20.0 * uCrush.y;
        float tc = mix (t, floor (t * rateHz) / rateHz, uOn2.y * uCrush.z * (0.10 + 0.30 * uCrush.y));

        vec3 dA = normalize (vec3 ( 0.80,  0.32, -0.50));
        vec3 dB = normalize (vec3 (-0.42,  0.90,  0.20));
        vec3 dC = normalize (vec3 ( 0.10, -0.62,  0.78));
        vec3 dD = normalize (vec3 (-0.70, -0.20, -0.68));

        // idle life: barely-there swell, the orb rests as a near-sphere
        float form = 0.013 * sin (dot (n, dA) * 3.0 + tc * 0.8)
                   + 0.009 * sin (dot (n, dB) * 5.0 - tc * 0.6 + 1.3);

        // EQ: four spatial bands, SWELL lobes -> SHIMMER ripples
        float b1 = sin (dot (n, dA) * (2.0 + 2.0 * uEQF.x) + tc * 0.7);
        float b2 = sin (dot (n, dB) * (4.5 + 2.5 * uEQF.y) - tc * 0.9 + 1.7);
        float b3 = sin (dot (n, dC) * (8.0 + 4.0 * uEQF.z) + tc * 1.4 + 3.1);
        float b4 = sin (dot (n, dD) * (14.0 + 7.0 * uEQF.w) - tc * 1.9 + 5.2);

        // Thrust calms the low-lobe energy (like its sidechain LF cut)
        float thrustCalm = 1.0 - 0.55 * uComp.z * uOn1.y;
        form += uOn1.x * 0.12 * (uEQ.x * b1 * thrustCalm + uEQ.y * b2 + 0.8 * uEQ.z * b3 + 0.6 * uEQ.w * b4);

        // the shape blooms with the audio level, calm sphere when silent
        float d = form * (0.38 + 0.85 * uLevel);

        // audio breath
        d += uLevel * 0.09 * sin (dot (n, dB) * 6.0 + t * 7.0);

        // touch ripples expanding from module poles (always full strength)
        for (int i = 0; i < 8; ++i)
        {
            float amp = uRipS[i] * exp (-uRip[i].w * 2.2);
            if (amp < 0.004)
                continue;                                    // skip spent ripples
            float ang  = acos (clamp (dot (n, uRip[i].xyz), -1.0, 1.0));
            float ring = exp (-pow ((ang - uRip[i].w * 2.6) * 4.0, 2.0));
            d += amp * 0.13 * ring;
        }

        // COMPRESSOR: transient bulges escape a slow attack (audio-driven)
        float pulse = pow (max (0.0, sin (t * 1.35)), 6.0);
        d += uOn1.y * uComp.y * 0.09 * pulse * (0.15 + 0.85 * uLevel) * sin (dot (n, dC) * 3.0 + t);

        // ...then the squash compresses the deformation's dynamic range
        float knee = mix (6.0, 2.5, uComp.w);          // OLD (feedback) = softer
        d = d / (1.0 + uOn1.y * uComp.x * knee * abs (d));

        // LIMITER: hard ceiling shell flat-tops whatever pokes through
        float ceilAmt = mix (0.30, 0.09, uLim.y);
        d = mix (d, min (d, ceilAmt), uOn1.z);

        // BIT CRUSHER: terrace the surface into quantized steps
        float steps = mix (26.0, 4.0, uCrush.x);
        d = mix (d, floor (d * steps) / steps, uOn2.y * uCrush.z);

        return d;
    }

    float map (vec3 p, float t)
    {
        p -= uCenter.xyz;
        vec3 q = rotX (0.45 + 0.20 * sin (uTime * 0.21)) * (rotY (uSpin) * p);

        float d = disp (normalize (q), t);

        // heaviness: bass-weighted patches carry their mass low
        float down = clamp (-p.y / max (length (p), 1.0e-4), 0.0, 1.0);
        d *= 1.0 + uLife.x * 0.45 * down;

        return length (p) - (uRadius + d);
    }

    void main()
    {
        vec2 uv = vPos;
        uv.x *= uAspect;

        vec3 ro = vec3 (0.0, 0.0, -2.2);
        vec3 rd = normalize (vec3 (uv * 0.62, 1.0));

        float t = 0.0, minD = 1e9, hitT = -1.0;
        for (int i = 0; i < 48; ++i)
        {
            vec3 p = ro + rd * t;
            float d = map (p, uTime);
            minD = min (minD, d);
            if (d < 0.0025) { hitT = t; break; }
            t += max (d * 0.9, 0.005);
            if (t > 4.0) break;
        }

        // warm CUE palette, sliding to frozen ice blue when HALFTIME runs
        vec3 orange = mix (vec3 (0.886, 0.345, 0.169), vec3 (0.400, 0.660, 0.880), uPalette);
        vec3 deep   = mix (vec3 (0.620, 0.205, 0.098), vec3 (0.160, 0.360, 0.580), uPalette);
        vec3 peach  = mix (vec3 (0.955, 0.700, 0.560), vec3 (0.720, 0.860, 0.950), uPalette);
        vec3 white  = mix (vec3 (0.995, 0.940, 0.880), vec3 (0.920, 0.970, 1.000), uPalette);
        vec3 teal   = vec3 (0.440, 0.760, 0.660);   // reverb atmosphere
        vec3 violet = vec3 (0.610, 0.530, 0.870);   // delay echoes
        vec3 bg = pow(vec3(17.0/255.0,18.0/255.0,20.0/255.0),vec3(1.0/0.92)) / 0.995;

        vec3 col = bg;

        if (hitT > 0.0)
        {
            vec3 p = ro + rd * hitT;
            vec2 e = vec2 (0.0045, 0.0);
            vec3 nrm = normalize (vec3 (map (p + e.xyy, uTime) - map (p - e.xyy, uTime),
                                        map (p + e.yxy, uTime) - map (p - e.yxy, uTime),
                                        map (p + e.yyx, uTime) - map (p - e.yyx, uTime)));

            float facing = max (0.0, dot (nrm, -rd));
            float fres   = pow (1.0 - facing, 2.5);

            // smokey marbling: broad and soft at rest, livelier with audio
            vec3 q = rotY (uSpin) * (p - uCenter.xyz);
            float smoke = 0.5 + 0.5 * fbm (q * 2.0 + vec3 (0.0, -uTime * 0.16, 0.0));
            smoke = mix (smoke, 0.5 + 0.5 * fbm (q * 1.4), uVerb.w * uOn1.w * 0.6);

            // vertical orange->peach gradient (logo), smoke pulls it whiter
            vec3 base = mix (peach, orange, clamp (0.42 + 1.1 * p.y, 0.0, 1.0));
            base = mix (base, deep,  0.35 * clamp (-p.y * 1.6, 0.0, 1.0));
            base = mix (base, white, smoke * (0.14 + 0.16 * uLevel + 0.12 * uVerb.x * uOn1.w));

            vec3 L = normalize (vec3 (-0.48, -0.62, -0.62));
            float key = max (0.0, dot (nrm, L));

            col = base * (0.34 + 0.80 * key);
            col += white * 0.30 * pow (key, 9.0);                     // hot spot
            col += white * fres * (0.22 + 0.30 * uVerb.x * uOn1.w + 0.20 * uLevel);   // rim glow

            // STEREO IMAGER: warm/cool lateral split of the shading
            float w = (uImg.x - 1.0) * uOn2.z;
            float split = nrm.x * w;
            col += vec3 (0.10, 0.015, -0.045) * split * 2.2;

            // DELAY: echo shells of the orb's past shape, etched as rings
            for (int k = 1; k <= 2; ++k)
            {
                float dtG   = (0.18 + 0.55 * uDly.y) * float (k);
                float ghost = map (p, uTime - dtG);
                float rim   = exp (-abs (ghost) * 46.0);
                col += violet * rim * uOn2.x * uDly.x * pow (uDly.z, float (k)) * 0.9;
            }
        }
        else
        {
            // warm halo, breathing with the audio
            float glow = 1.0 / (1.0 + minD * minD * 260.0);
            col += orange * glow * (0.18 + 0.55 * uLevel);
            col += white * glow * glow * 0.12;

            // REVERB builds the atmosphere: teal fog drifting around the orb.
            // SIZE extends its reach, DECAY thickens it, MIX sets density.
            float verbAmt = uVerb.x * uOn1.w;
            if (verbAmt > 0.001)
            {
                float fogN = 0.5 + 0.5 * fbm (vec3 (uv * 2.3, 0.7)
                                              + vec3 (0.0, -uTime * 0.06, uTime * 0.04));
                float reach = 1.0 / (1.0 + minD * minD * (34.0 - 26.0 * uVerb.y));
                col += teal  * fogN * reach * verbAmt * (0.40 + 0.40 * uVerb.z);
                col += white * fogN * reach * verbAmt * 0.10;
            }

            // DELAY populates the environment: violet ghost orbs trailing
            // behind on the orbit path
            vec3 gcA = uCenter.xyz + uGhostA.xyz;
            vec3 ocA = ro - gcA;
            float bA = dot (ocA, rd);
            float perpA = length (ocA - bA * rd);
            col += violet * exp (-abs (perpA - uRadius * 0.92) * 26.0) * uGhostA.w;

            vec3 gcB = uCenter.xyz + uGhostB.xyz;
            vec3 ocB = ro - gcB;
            float bB = dot (ocB, rd);
            float perpB = length (ocB - bB * rd);
            col += violet * exp (-abs (perpB - uRadius * 0.92) * 26.0) * uGhostB.w * 0.7;
        }

        // OUTPUT trim = exposure
        col *= 0.72 + 0.55 * uMaster.y;
        col = pow (col, vec3 (0.92));

        gl_FragColor = vec4 (col, 1.0);
    }
