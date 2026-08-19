#pragma once

#include "UI/ModulePanel.h"
#include "Parameters.h"
#include <cmath>
#include <array>
#include <algorithm>

namespace cue
{
    // ========================================================================
    // ReverbSpace — a chamber you can watch working.
    //
    // Every burst tells the whole reverb story in one gesture:
    //   source flash -> PRE-DLY pause -> wavefront expands to the walls ->
    //   the walls flash -> scattered rays bounce around and fade out.
    //
    // Knobs shape the chamber and the energy inside it:
    // - SIZE:     room volume; big rooms take longer to cross, so reflections
    //             arrive further apart.
    // - WIDTH:    stretches the room on X and lowers the ceiling — a narrow
    //             booth opens out into a wide hall.
    // - DECAY:    how long rays survive (the tail), plus the drift speed.
    // - DAMP:     energy absorbed at every wall hit; rays lose their sheen
    //             and die off after fewer bounces.
    // - PRE-DLY:  the gap between the source flash and the wavefront leaving.
    // - MIX:      how brightly the whole field is lit.
    // - MOUSE:    drag to orbit (flick to spin), double-click to recentre.
    // ========================================================================
    class ReverbSpace final : public juce::Component,
                              private juce::Timer
    {
    public:
        explicit ReverbSpace (juce::AudioProcessorValueTreeState& s) : apvts (s)
        {
            snapSmoothedToParams();
            lastMs = juce::Time::getMillisecondCounterHiRes();
            startTimerHz (60);
        }

        void mouseDown (const juce::MouseEvent& e) override
        {
            lastMousePos = e.position;
            isDragging   = true;
            spinBoost    = 0.0f;
        }

        void mouseDrag (const juce::MouseEvent& e) override
        {
            const auto delta = e.position - lastMousePos;
            userYaw   += delta.x * 0.014f;
            userPitch += delta.y * 0.014f;
            userPitch  = juce::jlimit (kMinPitch - basePitch, kMaxPitch - basePitch, userPitch);
            dragVelX   = delta.x * 0.014f;
            lastMousePos = e.position;
        }

        void mouseUp (const juce::MouseEvent&) override
        {
            isDragging = false;
            // Flick to keep it spinning; the boost bleeds off over ~1 s.
            spinBoost  = juce::jlimit (-4.0f, 4.0f, dragVelX * 22.0f);
            dragVelX   = 0.0f;
        }

        void mouseDoubleClick (const juce::MouseEvent&) override
        {
            userYaw = userPitch = spinBoost = 0.0f;
        }

        void paint (juce::Graphics& g) override
        {
            const auto b = getLocalBounds().toFloat().reduced (2.0f);
            if (b.getWidth() < 40.0f || b.getHeight() < 28.0f)
                return;

            const auto centre = b.getCentre();

            // ---- 1. Well ------------------------------------------------
            g.setColour (colours::slot);
            g.fillRoundedRectangle (b, 4.0f);

            // ---- Chamber geometry ---------------------------------------
            // WIDTH stretches X and drops the ceiling; the room is then sized
            // so its projection — including the perspective magnification of
            // the near corner — always clears the well.
            const float halfW = b.getWidth()  * 0.5f - 5.0f;
            const float halfH = b.getHeight() * 0.5f - 5.0f;

            const float hxu = 1.0f + 0.55f * sWidth;         // half-extents per unit
            const float hyu = 1.0f - 0.12f * sWidth;

            const float pitch = juce::jlimit (kMinPitch, kMaxPitch, basePitch + userPitch);
            const float cp = std::cos (pitch), sp = std::sin (pitch);

            // X uses the worst case over yaw so the auto-orbit never pumps the
            // room in and out; Y follows the current pitch, so tilting simply
            // eases the camera back a little.
            const float extX = std::sqrt (hxu * hxu + 1.0f);
            const float extY = hyu * std::abs (cp) + extX * std::abs (sp);
            const float persp = 1.24f;                       // near-corner magnification

            const float fitScale  = juce::jmin (halfW / (extX * persp), halfH / (extY * persp));
            const float roomScale = fitScale * (0.54f + 0.46f * sSize);
            const float hx = roomScale * hxu;
            const float hy = roomScale * hyu;
            const float hz = roomScale;

            // Overall luminance: MIX drives it, but never all the way to black
            // so the room stays readable at 0 %.
            const float lum = 0.28f + 0.72f * sMix;

            // DAMP pulls the accent away from its bright sheen towards a
            // deeper, absorbed teal.
            const juce::Colour wallTint = colours::cueTeal.darker (0.35f * sDamp);
            const juce::Colour hotTint  = colours::cueTeal.interpolatedWith (colours::cueIce, 0.55f * (1.0f - sDamp));

            // ---- 2. Camera ----------------------------------------------
            const float yaw = viewYaw + userYaw;
            const float cy = std::cos (yaw), sy = std::sin (yaw);

            // Rotation only — valid for direction vectors (face normals).
            auto rotateDir = [=] (Vec3 v) -> Vec3
            {
                const float x1 =  v.x * cy + v.z * sy;
                const float z1 = -v.x * sy + v.z * cy;
                return { x1, v.y * cp - z1 * sp, v.y * sp + z1 * cp };
            };

            // Room units (-1..1 per axis) -> view space pixels. +Z is towards
            // the camera, +Y is down (screen convention).
            auto toView = [=] (Vec3 v) -> Vec3
            {
                const float x0 = v.x * hx, y0 = v.y * hy, z0 = v.z * hz;
                const float x1 =  x0 * cy + z0 * sy;
                const float z1 = -x0 * sy + z0 * cy;
                return { x1, y0 * cp - z1 * sp, y0 * sp + z1 * cp };
            };

            // Gentle telephoto: enough parallax to read as a room, not so much
            // that the near wall balloons.
            const float camDist = fitScale * 13.0f;
            auto project = [=] (const Vec3& v) -> juce::Point<float>
            {
                const float f = camDist / juce::jmax (camDist * 0.3f, camDist - v.z);
                return { centre.x + v.x * f, centre.y + v.y * f };
            };
            auto plot = [&] (Vec3 roomPt) { return project (toView (roomPt)); };

            // ---- 3. Room corners ----------------------------------------
            static const Vec3 corners[8] = {
                { -1.0f, -1.0f, -1.0f }, {  1.0f, -1.0f, -1.0f },
                {  1.0f,  1.0f, -1.0f }, { -1.0f,  1.0f, -1.0f },
                { -1.0f, -1.0f,  1.0f }, {  1.0f, -1.0f,  1.0f },
                {  1.0f,  1.0f,  1.0f }, { -1.0f,  1.0f,  1.0f }
            };

            Vec3 viewPts[8];
            juce::Point<float> projPts[8];
            for (int i = 0; i < 8; ++i)
            {
                viewPts[i] = toView (corners[i]);
                projPts[i] = project (viewPts[i]);
            }

            // ---- 4. Walls -----------------------------------------------
            // Faces are listed in wall-index order (matching bounceAxis); only
            // the walls facing away from the camera are filled, so we are always
            // looking into the room rather than at a solid block.
            struct Face { int i0, i1, i2, i3; float nx, ny, nz; };
            static const Face faces[6] = {
                { 4, 5, 6, 7,  0.0f,  0.0f,  1.0f },   // 0 front  (+Z)
                { 0, 1, 2, 3,  0.0f,  0.0f, -1.0f },   // 1 back   (-Z)
                { 0, 1, 5, 4,  0.0f, -1.0f,  0.0f },   // 2 ceiling(-Y)
                { 3, 2, 6, 7,  0.0f,  1.0f,  0.0f },   // 3 floor  (+Y)
                { 0, 4, 7, 3, -1.0f,  0.0f,  0.0f },   // 4 left   (-X)
                { 1, 5, 6, 2,  1.0f,  0.0f,  0.0f }    // 5 right  (+X)
            };

            for (int f = 0; f < 6; ++f)
            {
                // Scale is diagonal and positive, so rotating the raw normal
                // gives the correct facing test even for a stretched room.
                const auto n = rotateDir ({ faces[f].nx, faces[f].ny, faces[f].nz });
                if (n.z > 0.0f)
                    continue;

                juce::Path wall;
                wall.startNewSubPath (projPts[faces[f].i0]);
                wall.lineTo (projPts[faces[f].i1]);
                wall.lineTo (projPts[faces[f].i2]);
                wall.lineTo (projPts[faces[f].i3]);
                wall.closeSubPath();

                // Ambient + the flash left by whatever last struck this wall.
                const float lit = juce::jlimit (0.0f, 0.85f,
                                                (0.05f + 0.05f * sMix + 0.55f * wallFlash[(size_t) f]) * lum);

                juce::ColourGradient wallGrad (hotTint.withAlpha (lit),
                                               centre.x, centre.y,
                                               wallTint.withAlpha (lit * 0.12f),
                                               centre.x + roomScale * 1.9f, centre.y,
                                               true);
                g.setGradientFill (wallGrad);
                g.fillPath (wall);
            }

            // ---- 5. Floor grid (the depth cue that sells the perspective) -
            {
                const float floorLit = juce::jlimit (0.0f, 0.55f,
                                                     (0.09f + 0.06f * sMix + 0.30f * wallFlash[3]) * lum);
                g.setColour (wallTint.withAlpha (floorLit));

                for (int i = 1; i < 4; ++i)
                {
                    const float t = -1.0f + 0.5f * (float) i;
                    const auto a = plot ({ t, 1.0f, -1.0f });
                    const auto b2 = plot ({ t, 1.0f,  1.0f });
                    const auto c = plot ({ -1.0f, 1.0f, t });
                    const auto d = plot ({  1.0f, 1.0f, t });
                    g.drawLine (a.x, a.y, b2.x, b2.y, 0.7f);
                    g.drawLine (c.x, c.y, d.x, d.y, 0.7f);
                }
            }

            // ---- 6. Far edges --------------------------------------------
            static const std::pair<int, int> edges[12] = {
                { 0, 1 }, { 1, 2 }, { 2, 3 }, { 3, 0 },   // back square
                { 4, 5 }, { 5, 6 }, { 6, 7 }, { 7, 4 },   // front square
                { 0, 4 }, { 1, 5 }, { 2, 6 }, { 3, 7 }    // struts
            };

            // Painter's order: draw the ones behind first so near edges win.
            std::array<int, 12> order {};
            for (int i = 0; i < 12; ++i) order[(size_t) i] = i;
            std::sort (order.begin(), order.end(), [&] (int a, int b2)
            {
                const float za = viewPts[edges[a].first].z + viewPts[edges[a].second].z;
                const float zb = viewPts[edges[b2].first].z + viewPts[edges[b2].second].z;
                return za < zb;
            });

            const float maxZ = juce::jmax (hx, hy, hz) * 1.74f;
            auto drawEdges = [&] (bool nearHalf)
            {
                for (int oi = 0; oi < 12; ++oi)
                {
                    const auto& e = edges[order[(size_t) oi]];
                    const float avgZ = (viewPts[e.first].z + viewPts[e.second].z) * 0.5f;
                    if ((avgZ > 0.0f) != nearHalf)
                        continue;

                    const float depth = juce::jlimit (0.0f, 1.0f, (avgZ + maxZ) / (2.0f * maxZ));
                    const float a = juce::jlimit (0.0f, 1.0f, (0.16f + 0.50f * depth) * lum);
                    g.setColour (wallTint.withAlpha (a));
                    g.drawLine (projPts[e.first].x,  projPts[e.first].y,
                                projPts[e.second].x, projPts[e.second].y,
                                0.9f + 0.7f * depth);
                }
            };
            drawEdges (false);

            // ---- 7. Source impulse ---------------------------------------
            {
                const float pulse = sourceFlash;
                const float coreR = 1.6f + 2.6f * pulse;
                const float haloR = coreR * (2.2f + 3.0f * pulse);

                g.setColour (hotTint.withAlpha (juce::jlimit (0.0f, 0.5f, 0.30f * pulse * lum)));
                g.fillEllipse (centre.x - haloR, centre.y - haloR, haloR * 2.0f, haloR * 2.0f);

                g.setColour (colours::cream.withAlpha (juce::jlimit (0.0f, 1.0f, (0.35f + 0.6f * pulse) * lum)));
                g.fillEllipse (centre.x - coreR, centre.y - coreR, coreR * 2.0f, coreR * 2.0f);
            }

            // ---- 8. Wavefronts (room-shaped shells racing to the walls) ---
            for (int s = 0; s < liveShells; ++s)
            {
                const auto& sh = shells[(size_t) s];
                const float a = juce::jlimit (0.0f, 1.0f, sh.energy * 0.42f * lum);
                if (a < 0.01f)
                    continue;

                g.setColour (hotTint.withAlpha (a));
                for (const auto& e : edges)
                {
                    const auto p0 = plot (scaled (corners[e.first],  sh.radius));
                    const auto p1 = plot (scaled (corners[e.second], sh.radius));
                    g.drawLine (p0.x, p0.y, p1.x, p1.y, 0.8f + 0.8f * sh.energy);
                }
            }

            // ---- 9. Reflection rays (the tail) ---------------------------
            for (int r = 0; r < liveRays; ++r)
            {
                const auto& ray = rays[(size_t) r];
                const float e0 = ray.energy;
                if (e0 < 0.02f)
                    continue;

                const auto rayCol = wallTint.interpolatedWith (hotTint, juce::jlimit (0.0f, 1.0f, e0));

                auto prev = plot (ray.p);
                for (int t = 0; t < ray.trailFill; ++t)
                {
                    const auto pt = plot (ray.trail[(size_t) t]);
                    const float fade = 1.0f - (float) t / (float) kTrail;
                    const float a = juce::jlimit (0.0f, 1.0f, e0 * fade * 0.55f * lum);
                    if (a > 0.01f)
                    {
                        g.setColour (rayCol.withAlpha (a));
                        g.drawLine (prev.x, prev.y, pt.x, pt.y, 0.6f + 1.0f * fade * e0);
                    }
                    prev = pt;
                }

                // Head — brightest thing in the room while the energy is high.
                const auto head = plot (ray.p);
                const float headR = 0.9f + 1.5f * e0;
                g.setColour (rayCol.withAlpha (juce::jlimit (0.0f, 1.0f, 0.35f * e0 * lum)));
                g.fillEllipse (head.x - headR * 2.2f, head.y - headR * 2.2f, headR * 4.4f, headR * 4.4f);
                g.setColour (colours::cream.withAlpha (juce::jlimit (0.0f, 1.0f, (0.25f + 0.65f * e0) * lum)));
                g.fillEllipse (head.x - headR, head.y - headR, headR * 2.0f, headR * 2.0f);
            }

            // ---- 10. Near edges (drawn last so the box reads as glass) ----
            drawEdges (true);

            // ---- 11. Vignette + caption ----------------------------------
            juce::ColourGradient vig (juce::Colours::transparentBlack, centre.x, centre.y,
                                      juce::Colours::black.withAlpha (0.38f),
                                      centre.x, b.getY(), true);
            g.setGradientFill (vig);
            g.fillRoundedRectangle (b, 4.0f);

            g.setColour (colours::line.withAlpha (0.6f));
            g.drawRoundedRectangle (b, 4.0f, 1.0f);

            if (b.getWidth() > 100.0f && b.getHeight() > 40.0f)
            {
                g.setFont (monoFont (8.0f));
                g.setColour (colours::creamDim.withAlpha (0.5f));
                g.drawText ("3D SPACE", (int) b.getRight() - 60, (int) b.getY() + 4, 54, 10,
                            juce::Justification::right, false);
            }
        }

    private:
        struct Vec3 { float x, y, z; };

        static Vec3 scaled (const Vec3& v, float s) { return { v.x * s, v.y * s, v.z * s }; }

        // Pitch travel the fit calculation is sized for.
        static constexpr float kMinPitch = -0.20f;
        static constexpr float kMaxPitch =  0.80f;

        static constexpr int kMaxRays = 34;
        static constexpr int kTrail   = 7;

        struct Ray
        {
            Vec3  p { 0.0f, 0.0f, 0.0f };
            Vec3  d { 0.0f, 0.0f, 1.0f };
            float energy = 0.0f;
            int   trailFill = 0;
            std::array<Vec3, kTrail> trail {};
        };

        struct Shell { float radius = 0.0f; float energy = 0.0f; bool impacted = false; };

        // --------------------------------------------------------------------
        void timerCallback() override
        {
            const double nowMs = juce::Time::getMillisecondCounterHiRes();
            const float  dt    = (float) juce::jlimit (0.0, 0.05, (nowMs - lastMs) * 0.001);
            lastMs = nowMs;

            advance (dt);

            if (isShowing())
                repaint();
        }

        void advance (float dt)
        {
            // ---- smoothed parameters (~90 ms glide, so knob moves flow) ----
            const float k = juce::jmin (1.0f, dt * 11.0f);
            sSize  += (paramSize()  - sSize)  * k;
            sDecay += (paramDecay() - sDecay) * k;
            sDamp  += (paramDamp()  - sDamp)  * k;
            sPre   += (paramPre()   - sPre)   * k;
            sWidth += (paramWidth() - sWidth) * k;
            sMix   += (paramMix()   - sMix)   * k;

            // ---- camera drift ---------------------------------------------
            if (! isDragging)
                viewYaw += (0.10f + 0.28f * sDecay + spinBoost) * dt;

            spinBoost *= std::exp (-dt * 2.0f);
            if (viewYaw > juce::MathConstants<float>::twoPi)
                viewYaw -= juce::MathConstants<float>::twoPi;

            // ---- decay of the transient lighting ---------------------------
            sourceFlash *= std::exp (-dt * 3.4f);
            const float wallFade = std::exp (-dt * (2.4f + 3.6f * sDamp));
            for (auto& w : wallFlash)
                w *= wallFade;

            // ---- burst scheduling ------------------------------------------
            // Long decays get a longer gap so the tail is never cut short.
            const float interval = 1.15f + 2.4f * sDecay;
            burstClock += dt;
            if (burstClock >= interval)
            {
                burstClock  = 0.0f;
                sourceFlash = 1.0f;
                preDelayLeft = 0.05f + 0.85f * sPre;   // PRE-DLY made visible
                burstPending = true;
            }

            if (burstPending)
            {
                preDelayLeft -= dt;
                if (preDelayLeft <= 0.0f)
                {
                    burstPending = false;
                    spawnShell();
                }
            }

            // Bigger rooms take longer to cross: reflections spread out.
            const float speed = 1.45f / (0.55f + 0.95f * sSize);

            // ---- wavefronts -------------------------------------------------
            for (int s = liveShells - 1; s >= 0; --s)
            {
                auto& sh = shells[(size_t) s];

                if (! sh.impacted)
                {
                    sh.radius += speed * dt;
                    if (sh.radius >= 1.0f)
                    {
                        // The wavefront reaches every wall: they all light up,
                        // and the scattered energy becomes the ray tail.
                        sh.radius   = 1.0f;
                        sh.impacted = true;
                        for (auto& w : wallFlash)
                            w = juce::jmin (1.0f, w + sh.energy * 0.85f);
                        spawnRays (sh.energy);
                    }
                }
                else
                {
                    sh.energy *= std::exp (-dt * 6.5f);
                }

                if (sh.energy < 0.02f)
                    shells[(size_t) s] = shells[(size_t) --liveShells];
            }

            // ---- rays --------------------------------------------------------
            trailClock += dt;
            const bool pushTrail = (trailClock >= 0.030f);
            if (pushTrail)
                trailClock = 0.0f;

            // Tail length from DECAY; every wall hit costs energy, and DAMP
            // decides how much.
            const float decayTime  = 0.55f + 3.4f * sDecay;
            const float energyMul  = std::exp (-dt / decayTime);
            const float bounceLoss = 0.92f - 0.45f * sDamp;

            for (int r = liveRays - 1; r >= 0; --r)
            {
                auto& ray = rays[(size_t) r];

                if (pushTrail)
                    pushTrailPoint (ray);

                ray.p.x += ray.d.x * speed * dt;
                ray.p.y += ray.d.y * speed * dt;
                ray.p.z += ray.d.z * speed * dt;

                bool bounced = false;
                bounceAxis (ray.p.x, ray.d.x, ray.energy, 5, 4, bounced);
                bounceAxis (ray.p.y, ray.d.y, ray.energy, 3, 2, bounced);
                bounceAxis (ray.p.z, ray.d.z, ray.energy, 0, 1, bounced);

                if (bounced)
                {
                    ray.energy *= bounceLoss;
                    pushTrailPoint (ray);   // kink the trail at the wall
                }

                ray.energy *= energyMul;

                if (ray.energy < 0.03f)
                    rays[(size_t) r] = rays[(size_t) --liveRays];
            }
        }

        // Reflect one axis inside the -1..1 room and flash the wall it hit.
        void bounceAxis (float& p, float& d, float energy, int hiWall, int loWall, bool& bounced)
        {
            if (p > 1.0f)
            {
                p = 2.0f - p;
                d = -d;
                wallFlash[(size_t) hiWall] = juce::jmin (1.0f, wallFlash[(size_t) hiWall] + energy * 0.55f);
                bounced = true;
            }
            else if (p < -1.0f)
            {
                p = -2.0f - p;
                d = -d;
                wallFlash[(size_t) loWall] = juce::jmin (1.0f, wallFlash[(size_t) loWall] + energy * 0.55f);
                bounced = true;
            }
        }

        static void pushTrailPoint (Ray& ray)
        {
            for (int t = kTrail - 1; t > 0; --t)
                ray.trail[(size_t) t] = ray.trail[(size_t) (t - 1)];

            ray.trail[0]  = ray.p;
            ray.trailFill = juce::jmin (kTrail, ray.trailFill + 1);
        }

        void spawnShell()
        {
            if (liveShells >= (int) shells.size())
                liveShells = (int) shells.size() - 1;

            shells[(size_t) liveShells++] = { 0.0f, 1.0f, false };
        }

        // Scattered energy leaves the walls and heads back into the room.
        void spawnRays (float energy)
        {
            const int room = kMaxRays - liveRays;
            if (room <= 0)
                return;

            const int wanted = juce::jmin (room, 5 + juce::roundToInt (12.0f * sDecay));

            for (int i = 0; i < wanted; ++i)
            {
                const int wall = rng.nextInt (6);
                const float u = rng.nextFloat() * 1.8f - 0.9f;
                const float v = rng.nextFloat() * 1.8f - 0.9f;

                Ray ray;
                Vec3 inward { 0.0f, 0.0f, 0.0f };

                switch (wall)
                {
                    case 0: ray.p = {  u,  v,  1.0f }; inward = {  0.0f,  0.0f, -1.0f }; break;   // front
                    case 1: ray.p = {  u,  v, -1.0f }; inward = {  0.0f,  0.0f,  1.0f }; break;   // back
                    case 2: ray.p = {  u, -1.0f, v }; inward = {  0.0f,  1.0f,  0.0f }; break;    // ceiling
                    case 3: ray.p = {  u,  1.0f, v }; inward = {  0.0f, -1.0f,  0.0f }; break;    // floor
                    case 4: ray.p = { -1.0f, u,  v }; inward = {  1.0f,  0.0f,  0.0f }; break;    // left
                    default:ray.p = {  1.0f, u,  v }; inward = { -1.0f,  0.0f,  0.0f }; break;    // right
                }

                // Mostly inward, scattered enough that no two rays agree.
                const auto jitter = randomDirection();
                ray.d = normalised ({ inward.x * 0.75f + jitter.x * 0.85f,
                                      inward.y * 0.75f + jitter.y * 0.85f,
                                      inward.z * 0.75f + jitter.z * 0.85f });

                ray.energy    = energy * (0.65f + 0.35f * rng.nextFloat());
                ray.trailFill = 0;
                ray.trail.fill (ray.p);

                rays[(size_t) liveRays++] = ray;
            }
        }

        Vec3 randomDirection()
        {
            const float z = rng.nextFloat() * 2.0f - 1.0f;
            const float a = rng.nextFloat() * juce::MathConstants<float>::twoPi;
            const float r = std::sqrt (juce::jmax (0.0f, 1.0f - z * z));
            return { r * std::cos (a), r * std::sin (a), z };
        }

        static Vec3 normalised (Vec3 v)
        {
            const float len = std::sqrt (v.x * v.x + v.y * v.y + v.z * v.z);
            if (len < 1.0e-5f)
                return { 0.0f, 0.0f, 1.0f };
            return { v.x / len, v.y / len, v.z / len };
        }

        // ---- parameter access ------------------------------------------------
        float norm (const char* paramID) const
        {
            if (auto* raw = apvts.getRawParameterValue (paramID))
                return raw->load();
            return 0.0f;
        }

        float paramSize()  const { return norm (pid::revSize) / 100.0f; }
        float paramDamp()  const { return norm (pid::revDamp) / 100.0f; }
        float paramPre()   const { return norm (pid::revPredelay) / 200.0f; }
        float paramWidth() const { return norm (pid::revWidth) / 100.0f; }
        float paramMix()   const { return norm (pid::revMix) / 100.0f; }

        // Decay is a skewed 0.1–15 s range; match the skew so the animation
        // keeps responding across the whole knob travel instead of pinning.
        float paramDecay() const
        {
            const float lin = juce::jlimit (0.0f, 1.0f, (norm (pid::revDecay) - 0.1f) / 14.9f);
            return std::pow (lin, 0.45f);
        }

        void snapSmoothedToParams()
        {
            sSize  = paramSize();
            sDecay = paramDecay();
            sDamp  = paramDamp();
            sPre   = paramPre();
            sWidth = paramWidth();
            sMix   = paramMix();
        }

        juce::AudioProcessorValueTreeState& apvts;

        // Smoothed parameter mirrors — paint() only ever reads these.
        float sSize = 0.5f, sDecay = 0.3f, sDamp = 0.5f,
              sPre = 0.1f,  sWidth = 1.0f, sMix = 0.25f;

        // Camera
        float viewYaw   = 0.6f;
        float basePitch = 0.34f;      // looking slightly down into the room
        float userYaw   = 0.0f;
        float userPitch = 0.0f;
        float spinBoost = 0.0f;
        float dragVelX  = 0.0f;

        // Energy field
        std::array<Ray, kMaxRays> rays {};
        int liveRays = 0;
        std::array<Shell, 3> shells {};
        int liveShells = 0;
        std::array<float, 6> wallFlash { { 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f } };
        float sourceFlash  = 0.0f;
        float burstClock   = 0.0f;
        float preDelayLeft = 0.0f;
        bool  burstPending = false;
        float trailClock   = 0.0f;

        double lastMs = 0.0;
        juce::Random rng;
        juce::Point<float> lastMousePos;
        bool isDragging = false;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ReverbSpace)
    };

    // ========================================================================
    // ReverbPanel — Volumetric algorithmic reverb processor.
    // Top: Interactive 3D Acoustic Room Cube.
    // Row 1 (Geometry & Time):  SIZE    | DECAY | PRE-DLY
    // Row 2 (Texture & Output): DAMP    | WIDTH | MIX
    // ========================================================================
    class ReverbPanel final : public ModulePanel
    {
    public:
        explicit ReverbPanel (juce::AudioProcessorValueTreeState& s)
            : ModulePanel (s, "REVERB", pid::revOn, colours::cueTeal)
        {
            addAndMakeVisible (space);
        }

    private:
        // Acoustic Geometry & Timing
        juce::Slider& size     { addKnob (pid::revSize,     "SIZE",    " %",  0) };
        juce::Slider& decay    { addKnob (pid::revDecay,    "DECAY",   " S",  1) };
        juce::Slider& predelay { addKnob (pid::revPredelay, "PRE-DLY", " MS", 0) };

        // Acoustic Material & Output
        juce::Slider& damp     { addKnob (pid::revDamp,     "DAMP",    " %",  0) };
        juce::Slider& width    { addKnob (pid::revWidth,    "WIDTH",   " %",  0) };
        juce::Slider& mix      { addKnob (pid::revMix,      "MIX",     " %",  0) };

        ReverbSpace space { apvts };

        void layoutContent (juce::Rectangle<int> area) override
        {
            // Top: 3D Reverb Space Viewport
            const int spaceH = juce::jlimit (48, 140, juce::roundToInt ((float) area.getHeight() * 0.40f));
            space.setBounds (area.removeFromTop (spaceH).reduced (2, 0));
            area.removeFromTop (2);

            // Two strategic rows of rotary controls below 3D room
            const int h2 = area.getHeight() / 2;
            auto row1 = area.removeFromTop (h2);
            auto row2 = area;

            // Row 1: Geometry & Time [ SIZE ] [ DECAY ] [ PRE-DLY ]
            const int colW1 = row1.getWidth() / 3;
            placeKnob (size,     row1.removeFromLeft (colW1), 50);
            placeKnob (decay,    row1.removeFromLeft (colW1), 50);
            placeKnob (predelay, row1, 50);

            // Row 2: Texture & Output [ DAMP ] [ WIDTH ] [ MIX ]
            const int colW2 = row2.getWidth() / 3;
            placeKnob (damp,     row2.removeFromLeft (colW2), 50);
            placeKnob (width,    row2.removeFromLeft (colW2), 50);
            placeKnob (mix,      row2, 50);
        }

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ReverbPanel)
    };
}
