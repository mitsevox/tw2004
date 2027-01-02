// SunFlr.c: the sun flare. It is set up for the players' views, and measures how much of the sun each
// one sees as the view's glows are updated (GlowMgr.c). Nothing in this game draws the flare.

#include "glows.h"
#include "camera.h"

static void SF_vBuildSaturationPolys(void);
static void SF_vEnableSunFlare(u8 boEnable_p);

SF_SSunFlareMgr gSunFlareMgr;
SF_SSunFlareMgr* gpSunFlareMgr = &gSunFlareMgr;

// The sun itself.
SF_SSunFlareListForSun gSunFlareSunLists[SUNFLARE_NUM_LISTS] = {
    { {
        { {0.0f, 0.0f, 0.0f, 0.0f}, {1.0f, 1.0f, 1.0f, 0.2f},
          -1.0f, 0.4f, 0.0f, 0.0f, 0.0f, 1, GLOW_RING_32 },
    }, 1 },
    { {
        { {0.0f, 0.0f, 0.0f, 0.0f}, {1.0f, 1.0f, 1.0f, 0.2f},
          -1.0f, 0.4f, 0.0f, 0.0f, 0.0f, 1, GLOW_RING_32 },
    }, 1 },
    { {
        { {0.0f, 0.0f, 0.0f, 0.0f}, {1.0f, 1.0f, 1.0f, 0.3f},
          -1.0f, 0.4f, 0.0f, 0.0f, 0.0f, 1, GLOW_RING_32 },
    }, 1 },
};

// The glow round the sun, and in the first two lists the stars on it.
SF_SSunFlareListForGlows gSunFlareGlowLists[SUNFLARE_NUM_LISTS] = {
    { {
        { {0.0f, 0.0f, 0.0f, 0.0f}, {1.0f, 1.0f, 1.0f, 0.1f},
          -1.0f, 0.8f, 0.0f, 0.0f, 0.0f, 1, GLOW_RING_32 },
        { {0.0f, 0.0f, 0.0f, 0.0f}, {1.0f, 1.0f, 1.0f, 0.04f},
          -1.0f, 0.8f, 0.0f, 0.0f, 2.0f, 1, GLOW_STAR_2 },
        { {0.0f, 0.0f, 0.0f, 0.0f}, {1.0f, 1.0f, 1.0f, 0.04f},
          -1.0f, 0.6f, 0.0f, PI / 4.0f, 2.0f, 1, GLOW_STAR_2 },
        { {0.0f, 0.0f, 0.0f, 0.0f}, {1.0f, 1.0f, 1.0f, 0.04f},
          -1.0f, 0.4f, 0.0f, PI / 8.0f, 2.0f, 1, GLOW_STAR_2 },
        { {0.0f, 0.0f, 0.0f, 0.0f}, {1.0f, 1.0f, 1.0f, 0.04f}, -1.0f, 0.3f, 0.0f, 3.0f * PI / 8.0f,
          2.0f, 1, GLOW_STAR_2 },
    }, 5 },
    { {
        { {0.0f, 0.0f, 0.0f, 0.0f}, {1.0f, 1.0f, 1.0f, 0.1f},
          -1.0f, 0.5f, 0.0f, 0.0f, 0.0f, 1, GLOW_RING_32 },
        { {0.0f, 0.0f, 0.0f, 0.0f}, {1.0f, 1.0f, 1.0f, 0.04f},
          -1.0f, 0.4f, 0.0f, 0.0f, 2.0f, 1, GLOW_STAR_2 },
        { {0.0f, 0.0f, 0.0f, 0.0f}, {1.0f, 1.0f, 1.0f, 0.04f},
          -1.0f, 0.3f, 0.0f, PI / 4.0f, 2.0f, 1, GLOW_STAR_2 },
        { {0.0f, 0.0f, 0.0f, 0.0f}, {1.0f, 1.0f, 1.0f, 0.04f},
          -1.0f, 0.2f, 0.0f, PI / 8.0f, 2.0f, 1, GLOW_STAR_2 },
        { {0.0f, 0.0f, 0.0f, 0.0f}, {1.0f, 1.0f, 1.0f, 0.04f}, -1.0f, 0.1f, 0.0f, 3.0f * PI / 8.0f,
          2.0f, 1, GLOW_STAR_2 },
    }, 5 },
    { {
        { {0.0f, 0.0f, 0.0f, 0.0f}, {1.0f, 1.0f, 1.0f, 0.1f},
          -1.0f, 0.5f, 0.0f, 0.0f, 0.0f, 1, GLOW_RING_32 },
    }, 1 },
};

// The lens flare: rings round the sun (not in the last list), then discs and rings along the flare's
// line, each one built of rings that meet at nearly the same color.
SF_SSunFlareListForFlares gSunFlareFlareLists[SUNFLARE_NUM_LISTS] = {
    { {
        { {0.0f, 0.0f, 0.0f, 0.0f}, {1.0f, 1.0f, 1.0f, 0.02f},
          -1.0f, 0.5f, 0.48f, 0.0f, 0.0f, 0, GLOW_RING_32 },
        { {1.0f, 1.0f, 1.0f, 0.02f}, {0.5f, 0.5f, 1.0f, 0.04f},
          -1.0f, 0.48f, 0.46f, 0.0f, 0.0f, 0, GLOW_RING_32 },
        { {0.5f, 0.5f, 1.0f, 0.02f}, {1.0f, 0.5f, 0.5f, 0.04f},
          -1.0f, 0.46f, 0.44f, 0.0f, 0.0f, 0, GLOW_RING_32 },
        { {1.0f, 0.5f, 0.5f, 0.02f}, {0.0f, 0.0f, 0.0f, 0.0f},
          -1.0f, 0.44f, 0.42f, 0.0f, 0.0f, 0, GLOW_RING_32 },
        { {1.0f, 0.5f, 0.5f, 0.0f}, {1.0f, 0.5f, 0.5f, 0.14f},
          -1.0f, 0.22f, 0.19f, 0.0f, 0.0f, 0, GLOW_RING_32 },
        { {1.0f, 0.5f, 0.5f, 0.14f}, {1.0f, 0.0f, 0.5f, 0.14f},
          -1.0f, 0.19f, 0.17f, 0.0f, 0.0f, 0, GLOW_RING_32 },
        { {1.0f, 0.0f, 0.5f, 0.14f}, {1.0f, 0.0f, 0.5f, 0.0f},
          -1.0f, 0.17f, 0.16f, 0.0f, 0.0f, 0, GLOW_RING_32 },
        { {1.0f, 0.8f, 0.0f, 0.0f}, {1.0f, 0.8f, 0.0f, 0.1f},
          1.0f, 0.4f, 0.37f, 0.0f, 0.0f, 1, GLOW_RING_32 },
        { {1.0f, 0.8f, 0.0f, 0.1f}, {0.0f, 1.0f, 1.0f, 0.1f},
          1.0f, 0.37f, 0.35f, 0.0f, 0.0f, 1, GLOW_RING_32 },
        { {0.0f, 1.0f, 1.0f, 0.1f}, {0.0f, 1.0f, 1.0f, 0.0f},
          1.0f, 0.35f, 0.32f, 0.0f, 0.0f, 1, GLOW_RING_32 },
        { {1.0f, 1.0f, 0.0f, 0.0f}, {1.0f, 1.0f, 0.0f, 0.12f},
          0.8f, 0.2f, 0.19f, 0.0f, 0.0f, 1, GLOW_RING_32 },
        { {1.0f, 1.0f, 0.0f, 0.12f}, {1.0f, 1.0f, 0.0f, 0.08f},
          0.8f, 0.19f, 0.18f, 0.0f, 0.0f, 1, GLOW_RING_32 },
        { {1.0f, 1.0f, 0.0f, 0.08f}, {1.0f, 1.0f, 0.0f, 0.0f},
          0.8f, 0.18f, 0.0f, 0.0f, 0.0f, 1, GLOW_RING_32 },
        { {1.0f, 0.7f, 0.0f, 0.0f}, {1.0f, 0.7f, 0.0f, 0.2f},
          0.5f, 0.15f, 0.14f, 0.0f, 0.0f, 1, GLOW_RING_32 },
        { {1.0f, 0.7f, 0.0f, 0.2f}, {1.0f, 0.7f, 0.0f, 0.12f},
          0.5f, 0.14f, 0.13f, 0.0f, 0.0f, 1, GLOW_RING_32 },
        { {1.0f, 0.7f, 0.0f, 0.12f}, {1.0f, 0.7f, 0.0f, 0.0f},
          0.5f, 0.13f, 0.0f, 0.0f, 0.0f, 1, GLOW_RING_32 },
        { {1.0f, 0.8f, 0.0f, 0.0f}, {1.0f, 0.8f, 0.0f, 0.3f},
          0.45f, 0.1f, 0.09f, 0.0f, 0.0f, 1, GLOW_RING_32 },
        { {1.0f, 0.8f, 0.0f, 0.3f}, {1.0f, 0.8f, 0.0f, 0.38f},
          0.45f, 0.09f, 0.08f, 0.0f, 0.0f, 1, GLOW_RING_32 },
        { {1.0f, 0.8f, 0.0f, 0.38f}, {1.0f, 0.8f, 0.0f, 0.3f},
          0.45f, 0.08f, 0.0f, 0.0f, 0.0f, 1, GLOW_RING_32 },
        { {1.0f, 0.8f, 0.0f, 0.0f}, {1.0f, 0.8f, 0.0f, 0.2f},
          0.49f, 0.05f, 0.04f, 0.0f, 0.0f, 1, GLOW_RING_32 },
        { {1.0f, 0.8f, 0.0f, 0.2f}, {1.0f, 0.8f, 0.0f, 0.18f},
          0.49f, 0.04f, 0.03f, 0.0f, 0.0f, 1, GLOW_RING_32 },
        { {1.0f, 0.8f, 0.0f, 0.18f}, {1.0f, 0.8f, 0.0f, 0.17f},
          0.49f, 0.03f, 0.0f, 0.0f, 0.0f, 1, GLOW_RING_32 },
        { {0.5f, 1.0f, 1.0f, 0.0f}, {0.5f, 1.0f, 1.0f, 0.2f},
          0.62f, 0.07f, 0.06f, 0.0f, 0.0f, 1, GLOW_RING_32 },
        { {0.5f, 1.0f, 1.0f, 0.2f}, {0.5f, 1.0f, 1.0f, 0.18f},
          0.62f, 0.06f, 0.05f, 0.0f, 0.0f, 1, GLOW_RING_32 },
        { {0.5f, 1.0f, 1.0f, 0.18f}, {0.5f, 1.0f, 1.0f, 0.17f},
          0.62f, 0.05f, 0.0f, 0.0f, 0.0f, 1, GLOW_RING_32 },
        { {0.5f, 1.0f, 1.0f, 0.0f}, {0.5f, 1.0f, 1.0f, 0.3f},
          0.64f, 0.03f, 0.02f, 0.0f, 0.0f, 1, GLOW_RING_32 },
        { {0.5f, 1.0f, 1.0f, 0.3f}, {0.5f, 1.0f, 1.0f, 0.28f},
          0.64f, 0.02f, 0.01f, 0.0f, 0.0f, 1, GLOW_RING_32 },
        { {0.5f, 1.0f, 1.0f, 0.28f}, {0.5f, 1.0f, 1.0f, 0.25f},
          0.64f, 0.01f, 0.0f, 0.0f, 0.0f, 1, GLOW_RING_32 },
        { {1.0f, 1.0f, 0.0f, 0.0f}, {1.0f, 1.0f, 1.0f, 0.5f},
          0.3f, 0.02f, 0.01f, 0.0f, 0.0f, 1, GLOW_RING_32 },
        { {1.0f, 1.0f, 1.0f, 0.5f}, {1.0f, 1.0f, 1.0f, 0.5f},
          0.3f, 0.01f, 0.0f, 0.0f, 0.0f, 1, GLOW_RING_32 },
        { {1.0f, 1.0f, 0.0f, 0.0f}, {1.0f, 1.0f, 1.0f, 0.6f},
          0.0f, 0.01f, 0.005f, 0.0f, 0.0f, 1, GLOW_RING_32 },
        { {1.0f, 1.0f, 1.0f, 0.6f}, {1.0f, 1.0f, 1.0f, 0.6f},
          0.0f, 0.005f, 0.0f, 0.0f, 0.0f, 1, GLOW_RING_32 },
        { {1.0f, 0.8f, 0.0f, 0.0f}, {1.0f, 0.8f, 0.0f, 0.2f},
          -0.1f, 0.05f, 0.04f, 0.0f, 0.0f, 1, GLOW_RING_32 },
        { {1.0f, 0.8f, 0.0f, 0.2f}, {1.0f, 0.8f, 0.0f, 0.18f},
          -0.1f, 0.04f, 0.03f, 0.0f, 0.0f, 1, GLOW_RING_32 },
        { {1.0f, 0.8f, 0.0f, 0.18f}, {1.0f, 0.8f, 0.0f, 0.17f},
          -0.1f, 0.03f, 0.0f, 0.0f, 0.0f, 1, GLOW_RING_32 },
        { {0.2f, 0.2f, 1.0f, 0.0f}, {0.2f, 0.2f, 1.0f, 0.2f},
          -0.32f, 0.12f, 0.11f, 0.0f, 0.0f, 1, GLOW_RING_32 },
        { {0.2f, 0.2f, 1.0f, 0.2f}, {0.2f, 0.2f, 1.0f, 0.15f},
          -0.32f, 0.11f, 0.1f, 0.0f, 0.0f, 1, GLOW_RING_32 },
        { {0.2f, 0.2f, 1.0f, 0.15f}, {0.2f, 0.2f, 1.0f, 0.0f},
          -0.32f, 0.1f, 0.0f, 0.0f, 0.0f, 1, GLOW_RING_32 },
        { {0.3f, 0.3f, 1.0f, 0.0f}, {0.3f, 0.3f, 1.0f, 0.3f},
          -0.3f, 0.06f, 0.05f, 0.0f, 0.0f, 1, GLOW_RING_32 },
        { {0.3f, 0.3f, 1.0f, 0.3f}, {0.3f, 0.3f, 1.0f, 0.28f},
          -0.3f, 0.05f, 0.04f, 0.0f, 0.0f, 1, GLOW_RING_32 },
        { {0.3f, 0.3f, 1.0f, 0.28f}, {0.3f, 0.3f, 1.0f, 0.25f},
          -0.3f, 0.04f, 0.0f, 0.0f, 0.0f, 1, GLOW_RING_32 },
        { {0.3f, 0.3f, 1.0f, 0.0f}, {0.3f, 0.3f, 1.0f, 0.4f},
          -0.4f, 0.04f, 0.03f, 0.0f, 0.0f, 1, GLOW_RING_32 },
        { {0.3f, 0.3f, 1.0f, 0.4f}, {0.3f, 0.3f, 1.0f, 0.37f},
          -0.4f, 0.03f, 0.02f, 0.0f, 0.0f, 1, GLOW_RING_32 },
        { {0.3f, 0.3f, 1.0f, 0.37f}, {0.3f, 0.3f, 1.0f, 0.36f},
          -0.4f, 0.02f, 0.0f, 0.0f, 0.0f, 1, GLOW_RING_32 },
    }, 44 },
    { {
        { {0.0f, 0.0f, 0.0f, 0.0f}, {1.0f, 1.0f, 1.0f, 0.02f},
          -1.0f, 0.5f, 0.48f, 0.0f, 0.0f, 0, GLOW_RING_32 },
        { {1.0f, 1.0f, 1.0f, 0.02f}, {0.5f, 0.5f, 1.0f, 0.04f},
          -1.0f, 0.48f, 0.46f, 0.0f, 0.0f, 0, GLOW_RING_32 },
        { {0.5f, 0.5f, 1.0f, 0.02f}, {1.0f, 0.5f, 0.5f, 0.04f},
          -1.0f, 0.46f, 0.44f, 0.0f, 0.0f, 0, GLOW_RING_32 },
        { {1.0f, 0.5f, 0.5f, 0.02f}, {0.0f, 0.0f, 0.0f, 0.0f},
          -1.0f, 0.44f, 0.42f, 0.0f, 0.0f, 0, GLOW_RING_32 },
        { {1.0f, 0.5f, 0.5f, 0.0f}, {1.0f, 0.5f, 0.5f, 0.14f},
          -1.0f, 0.22f, 0.19f, 0.0f, 0.0f, 0, GLOW_RING_32 },
        { {1.0f, 0.5f, 0.5f, 0.14f}, {1.0f, 0.0f, 0.5f, 0.14f},
          -1.0f, 0.19f, 0.17f, 0.0f, 0.0f, 0, GLOW_RING_32 },
        { {1.0f, 0.0f, 0.5f, 0.14f}, {1.0f, 0.0f, 0.5f, 0.0f},
          -1.0f, 0.17f, 0.16f, 0.0f, 0.0f, 0, GLOW_RING_32 },
        { {1.0f, 0.8f, 0.0f, 0.0f}, {1.0f, 0.8f, 0.0f, 0.1f},
          1.0f, 0.4f, 0.37f, 0.0f, 0.0f, 1, GLOW_RING_32 },
        { {1.0f, 0.8f, 0.0f, 0.1f}, {0.0f, 1.0f, 1.0f, 0.1f},
          1.0f, 0.37f, 0.35f, 0.0f, 0.0f, 1, GLOW_RING_32 },
        { {0.0f, 1.0f, 1.0f, 0.1f}, {0.0f, 1.0f, 1.0f, 0.0f},
          1.0f, 0.35f, 0.32f, 0.0f, 0.0f, 1, GLOW_RING_32 },
        { {1.0f, 1.0f, 0.0f, 0.0f}, {1.0f, 1.0f, 0.0f, 0.12f},
          0.8f, 0.2f, 0.19f, 0.0f, 0.0f, 1, GLOW_RING_32 },
        { {1.0f, 1.0f, 0.0f, 0.12f}, {1.0f, 1.0f, 0.0f, 0.08f},
          0.8f, 0.19f, 0.18f, 0.0f, 0.0f, 1, GLOW_RING_32 },
        { {1.0f, 1.0f, 0.0f, 0.08f}, {1.0f, 1.0f, 0.0f, 0.0f},
          0.8f, 0.18f, 0.0f, 0.0f, 0.0f, 1, GLOW_RING_32 },
        { {1.0f, 0.7f, 0.0f, 0.0f}, {1.0f, 0.7f, 0.0f, 0.2f},
          0.5f, 0.15f, 0.14f, 0.0f, 0.0f, 1, GLOW_RING_32 },
        { {1.0f, 0.7f, 0.0f, 0.2f}, {1.0f, 0.7f, 0.0f, 0.12f},
          0.5f, 0.14f, 0.13f, 0.0f, 0.0f, 1, GLOW_RING_32 },
        { {1.0f, 0.7f, 0.0f, 0.12f}, {1.0f, 0.7f, 0.0f, 0.0f},
          0.5f, 0.13f, 0.0f, 0.0f, 0.0f, 1, GLOW_RING_32 },
        { {1.0f, 0.8f, 0.0f, 0.0f}, {1.0f, 0.8f, 0.0f, 0.3f},
          0.45f, 0.1f, 0.09f, 0.0f, 0.0f, 1, GLOW_RING_32 },
        { {1.0f, 0.8f, 0.0f, 0.3f}, {1.0f, 0.8f, 0.0f, 0.38f},
          0.45f, 0.09f, 0.08f, 0.0f, 0.0f, 1, GLOW_RING_32 },
        { {1.0f, 0.8f, 0.0f, 0.38f}, {1.0f, 0.8f, 0.0f, 0.3f},
          0.45f, 0.08f, 0.0f, 0.0f, 0.0f, 1, GLOW_RING_32 },
        { {1.0f, 0.8f, 0.0f, 0.0f}, {1.0f, 0.8f, 0.0f, 0.2f},
          0.49f, 0.05f, 0.04f, 0.0f, 0.0f, 1, GLOW_RING_32 },
        { {1.0f, 0.8f, 0.0f, 0.2f}, {1.0f, 0.8f, 0.0f, 0.18f},
          0.49f, 0.04f, 0.03f, 0.0f, 0.0f, 1, GLOW_RING_32 },
        { {1.0f, 0.8f, 0.0f, 0.18f}, {1.0f, 0.8f, 0.0f, 0.17f},
          0.49f, 0.03f, 0.0f, 0.0f, 0.0f, 1, GLOW_RING_32 },
        { {0.5f, 1.0f, 1.0f, 0.0f}, {0.5f, 1.0f, 1.0f, 0.2f},
          0.62f, 0.07f, 0.06f, 0.0f, 0.0f, 1, GLOW_RING_32 },
        { {0.5f, 1.0f, 1.0f, 0.2f}, {0.5f, 1.0f, 1.0f, 0.18f},
          0.62f, 0.06f, 0.05f, 0.0f, 0.0f, 1, GLOW_RING_32 },
        { {0.5f, 1.0f, 1.0f, 0.18f}, {0.5f, 1.0f, 1.0f, 0.17f},
          0.62f, 0.05f, 0.0f, 0.0f, 0.0f, 1, GLOW_RING_32 },
        { {0.5f, 1.0f, 1.0f, 0.0f}, {0.5f, 1.0f, 1.0f, 0.3f},
          0.64f, 0.03f, 0.02f, 0.0f, 0.0f, 1, GLOW_RING_32 },
        { {0.5f, 1.0f, 1.0f, 0.3f}, {0.5f, 1.0f, 1.0f, 0.28f},
          0.64f, 0.02f, 0.01f, 0.0f, 0.0f, 1, GLOW_RING_32 },
        { {0.5f, 1.0f, 1.0f, 0.28f}, {0.5f, 1.0f, 1.0f, 0.25f},
          0.64f, 0.01f, 0.0f, 0.0f, 0.0f, 1, GLOW_RING_32 },
        { {1.0f, 1.0f, 0.0f, 0.0f}, {1.0f, 1.0f, 1.0f, 0.5f},
          0.3f, 0.02f, 0.01f, 0.0f, 0.0f, 1, GLOW_RING_32 },
        { {1.0f, 1.0f, 1.0f, 0.5f}, {1.0f, 1.0f, 1.0f, 0.5f},
          0.3f, 0.01f, 0.0f, 0.0f, 0.0f, 1, GLOW_RING_32 },
        { {1.0f, 1.0f, 0.0f, 0.0f}, {1.0f, 1.0f, 1.0f, 0.6f},
          0.0f, 0.01f, 0.005f, 0.0f, 0.0f, 1, GLOW_RING_32 },
        { {1.0f, 1.0f, 1.0f, 0.6f}, {1.0f, 1.0f, 1.0f, 0.6f},
          0.0f, 0.005f, 0.0f, 0.0f, 0.0f, 1, GLOW_RING_32 },
        { {1.0f, 0.8f, 0.0f, 0.0f}, {1.0f, 0.8f, 0.0f, 0.2f},
          -0.1f, 0.05f, 0.04f, 0.0f, 0.0f, 1, GLOW_RING_32 },
        { {1.0f, 0.8f, 0.0f, 0.2f}, {1.0f, 0.8f, 0.0f, 0.18f},
          -0.1f, 0.04f, 0.03f, 0.0f, 0.0f, 1, GLOW_RING_32 },
        { {1.0f, 0.8f, 0.0f, 0.18f}, {1.0f, 0.8f, 0.0f, 0.17f},
          -0.1f, 0.03f, 0.0f, 0.0f, 0.0f, 1, GLOW_RING_32 },
        { {0.2f, 0.2f, 1.0f, 0.0f}, {0.2f, 0.2f, 1.0f, 0.2f},
          -0.32f, 0.12f, 0.11f, 0.0f, 0.0f, 1, GLOW_RING_32 },
        { {0.2f, 0.2f, 1.0f, 0.2f}, {0.2f, 0.2f, 1.0f, 0.15f},
          -0.32f, 0.11f, 0.1f, 0.0f, 0.0f, 1, GLOW_RING_32 },
        { {0.2f, 0.2f, 1.0f, 0.15f}, {0.2f, 0.2f, 1.0f, 0.0f},
          -0.32f, 0.1f, 0.0f, 0.0f, 0.0f, 1, GLOW_RING_32 },
        { {0.3f, 0.3f, 1.0f, 0.0f}, {0.3f, 0.3f, 1.0f, 0.3f},
          -0.3f, 0.06f, 0.05f, 0.0f, 0.0f, 1, GLOW_RING_32 },
        { {0.3f, 0.3f, 1.0f, 0.3f}, {0.3f, 0.3f, 1.0f, 0.28f},
          -0.3f, 0.05f, 0.04f, 0.0f, 0.0f, 1, GLOW_RING_32 },
        { {0.3f, 0.3f, 1.0f, 0.28f}, {0.3f, 0.3f, 1.0f, 0.25f},
          -0.3f, 0.04f, 0.0f, 0.0f, 0.0f, 1, GLOW_RING_32 },
        { {0.3f, 0.3f, 1.0f, 0.0f}, {0.3f, 0.3f, 1.0f, 0.4f},
          -0.4f, 0.04f, 0.03f, 0.0f, 0.0f, 1, GLOW_RING_32 },
        { {0.3f, 0.3f, 1.0f, 0.4f}, {0.3f, 0.3f, 1.0f, 0.37f},
          -0.4f, 0.03f, 0.02f, 0.0f, 0.0f, 1, GLOW_RING_32 },
        { {0.3f, 0.3f, 1.0f, 0.37f}, {0.3f, 0.3f, 1.0f, 0.36f},
          -0.4f, 0.02f, 0.0f, 0.0f, 0.0f, 1, GLOW_RING_32 },
    }, 44 },
    { {
        { {1.0f, 0.8f, 0.0f, 0.0f}, {1.0f, 0.8f, 0.0f, 0.1f},
          1.0f, 0.4f, 0.37f, 0.0f, 0.0f, 1, GLOW_RING_32 },
        { {1.0f, 0.8f, 0.0f, 0.1f}, {0.0f, 1.0f, 1.0f, 0.1f},
          1.0f, 0.37f, 0.35f, 0.0f, 0.0f, 1, GLOW_RING_32 },
        { {0.0f, 1.0f, 1.0f, 0.1f}, {0.0f, 1.0f, 1.0f, 0.0f},
          1.0f, 0.35f, 0.32f, 0.0f, 0.0f, 1, GLOW_RING_32 },
        { {1.0f, 1.0f, 0.0f, 0.0f}, {1.0f, 1.0f, 0.0f, 0.12f},
          0.8f, 0.2f, 0.19f, 0.0f, 0.0f, 1, GLOW_RING_32 },
        { {1.0f, 1.0f, 0.0f, 0.12f}, {1.0f, 1.0f, 0.0f, 0.08f},
          0.8f, 0.19f, 0.18f, 0.0f, 0.0f, 1, GLOW_RING_32 },
        { {1.0f, 1.0f, 0.0f, 0.08f}, {1.0f, 1.0f, 0.0f, 0.0f},
          0.8f, 0.18f, 0.0f, 0.0f, 0.0f, 1, GLOW_RING_32 },
        { {1.0f, 0.7f, 0.0f, 0.0f}, {1.0f, 0.7f, 0.0f, 0.2f},
          0.5f, 0.15f, 0.14f, 0.0f, 0.0f, 1, GLOW_RING_32 },
        { {1.0f, 0.7f, 0.0f, 0.2f}, {1.0f, 0.7f, 0.0f, 0.12f},
          0.5f, 0.14f, 0.13f, 0.0f, 0.0f, 1, GLOW_RING_32 },
        { {1.0f, 0.7f, 0.0f, 0.12f}, {1.0f, 0.7f, 0.0f, 0.0f},
          0.5f, 0.13f, 0.0f, 0.0f, 0.0f, 1, GLOW_RING_32 },
        { {1.0f, 0.8f, 0.0f, 0.0f}, {1.0f, 0.8f, 0.0f, 0.3f},
          0.45f, 0.1f, 0.09f, 0.0f, 0.0f, 1, GLOW_RING_32 },
        { {1.0f, 0.8f, 0.0f, 0.3f}, {1.0f, 0.8f, 0.0f, 0.38f},
          0.45f, 0.09f, 0.08f, 0.0f, 0.0f, 1, GLOW_RING_32 },
        { {1.0f, 0.8f, 0.0f, 0.38f}, {1.0f, 0.8f, 0.0f, 0.3f},
          0.45f, 0.08f, 0.0f, 0.0f, 0.0f, 1, GLOW_RING_32 },
        { {1.0f, 0.8f, 0.0f, 0.0f}, {1.0f, 0.8f, 0.0f, 0.2f},
          0.49f, 0.05f, 0.04f, 0.0f, 0.0f, 1, GLOW_RING_32 },
        { {1.0f, 0.8f, 0.0f, 0.2f}, {1.0f, 0.8f, 0.0f, 0.18f},
          0.49f, 0.04f, 0.03f, 0.0f, 0.0f, 1, GLOW_RING_32 },
        { {1.0f, 0.8f, 0.0f, 0.18f}, {1.0f, 0.8f, 0.0f, 0.17f},
          0.49f, 0.03f, 0.0f, 0.0f, 0.0f, 1, GLOW_RING_32 },
        { {0.5f, 1.0f, 1.0f, 0.0f}, {0.5f, 1.0f, 1.0f, 0.2f},
          0.62f, 0.07f, 0.06f, 0.0f, 0.0f, 1, GLOW_RING_32 },
        { {0.5f, 1.0f, 1.0f, 0.2f}, {0.5f, 1.0f, 1.0f, 0.18f},
          0.62f, 0.06f, 0.05f, 0.0f, 0.0f, 1, GLOW_RING_32 },
        { {0.5f, 1.0f, 1.0f, 0.18f}, {0.5f, 1.0f, 1.0f, 0.17f},
          0.62f, 0.05f, 0.0f, 0.0f, 0.0f, 1, GLOW_RING_32 },
        { {0.5f, 1.0f, 1.0f, 0.0f}, {0.5f, 1.0f, 1.0f, 0.3f},
          0.64f, 0.03f, 0.02f, 0.0f, 0.0f, 1, GLOW_RING_32 },
        { {0.5f, 1.0f, 1.0f, 0.3f}, {0.5f, 1.0f, 1.0f, 0.28f},
          0.64f, 0.02f, 0.01f, 0.0f, 0.0f, 1, GLOW_RING_32 },
        { {0.5f, 1.0f, 1.0f, 0.28f}, {0.5f, 1.0f, 1.0f, 0.25f},
          0.64f, 0.01f, 0.0f, 0.0f, 0.0f, 1, GLOW_RING_32 },
        { {1.0f, 1.0f, 0.0f, 0.0f}, {1.0f, 1.0f, 1.0f, 0.5f},
          0.3f, 0.02f, 0.01f, 0.0f, 0.0f, 1, GLOW_RING_32 },
        { {1.0f, 1.0f, 1.0f, 0.5f}, {1.0f, 1.0f, 1.0f, 0.5f},
          0.3f, 0.01f, 0.0f, 0.0f, 0.0f, 1, GLOW_RING_32 },
        { {1.0f, 1.0f, 0.0f, 0.0f}, {1.0f, 1.0f, 1.0f, 0.6f},
          0.0f, 0.01f, 0.005f, 0.0f, 0.0f, 1, GLOW_RING_32 },
        { {1.0f, 1.0f, 1.0f, 0.6f}, {1.0f, 1.0f, 1.0f, 0.6f},
          0.0f, 0.005f, 0.0f, 0.0f, 0.0f, 1, GLOW_RING_32 },
        { {1.0f, 0.8f, 0.0f, 0.0f}, {1.0f, 0.8f, 0.0f, 0.2f},
          -0.1f, 0.05f, 0.04f, 0.0f, 0.0f, 1, GLOW_RING_32 },
        { {1.0f, 0.8f, 0.0f, 0.2f}, {1.0f, 0.8f, 0.0f, 0.18f},
          -0.1f, 0.04f, 0.03f, 0.0f, 0.0f, 1, GLOW_RING_32 },
        { {1.0f, 0.8f, 0.0f, 0.18f}, {1.0f, 0.8f, 0.0f, 0.17f},
          -0.1f, 0.03f, 0.0f, 0.0f, 0.0f, 1, GLOW_RING_32 },
        { {0.2f, 0.2f, 1.0f, 0.0f}, {0.2f, 0.2f, 1.0f, 0.2f},
          -0.32f, 0.12f, 0.11f, 0.0f, 0.0f, 1, GLOW_RING_32 },
        { {0.2f, 0.2f, 1.0f, 0.2f}, {0.2f, 0.2f, 1.0f, 0.15f},
          -0.32f, 0.11f, 0.1f, 0.0f, 0.0f, 1, GLOW_RING_32 },
        { {0.2f, 0.2f, 1.0f, 0.15f}, {0.2f, 0.2f, 1.0f, 0.0f},
          -0.32f, 0.1f, 0.0f, 0.0f, 0.0f, 1, GLOW_RING_32 },
        { {0.3f, 0.3f, 1.0f, 0.0f}, {0.3f, 0.3f, 1.0f, 0.3f},
          -0.3f, 0.06f, 0.05f, 0.0f, 0.0f, 1, GLOW_RING_32 },
        { {0.3f, 0.3f, 1.0f, 0.3f}, {0.3f, 0.3f, 1.0f, 0.28f},
          -0.3f, 0.05f, 0.04f, 0.0f, 0.0f, 1, GLOW_RING_32 },
        { {0.3f, 0.3f, 1.0f, 0.28f}, {0.3f, 0.3f, 1.0f, 0.25f},
          -0.3f, 0.04f, 0.0f, 0.0f, 0.0f, 1, GLOW_RING_32 },
        { {0.3f, 0.3f, 1.0f, 0.0f}, {0.3f, 0.3f, 1.0f, 0.4f},
          -0.4f, 0.04f, 0.03f, 0.0f, 0.0f, 1, GLOW_RING_32 },
        { {0.3f, 0.3f, 1.0f, 0.4f}, {0.3f, 0.3f, 1.0f, 0.37f},
          -0.4f, 0.03f, 0.02f, 0.0f, 0.0f, 1, GLOW_RING_32 },
        { {0.3f, 0.3f, 1.0f, 0.37f}, {0.3f, 0.3f, 1.0f, 0.36f},
          -0.4f, 0.02f, 0.0f, 0.0f, 0.0f, 1, GLOW_RING_32 },
    }, 37 },
};

// Builds the outline of the whole screen: points every tenth of a side, going round from (0, 1) and
// back to it, all with color 0. Vertex 0 is not filled. Nothing draws the outline.
static void SF_vBuildSaturationPolys(void) {
    int iPointCnt;
    int iPoint;

    iPointCnt = 0;
    iPointCnt++;
    for (iPoint = 0; iPoint < SUNFLARE_SIDE_STEPS; iPoint++) {
        gpSunFlareMgr->aSaturationVerts[iPointCnt][0] = 0.1f * iPoint;
        gpSunFlareMgr->aSaturationVerts[iPointCnt][1] = 1.0f;
        gpSunFlareMgr->aSaturationVerts[iPointCnt][2] = 1.0f;
        gpSunFlareMgr->aSaturationVerts[iPointCnt][3] = 1.0f;
        gpSunFlareMgr->aSaturationColors[iPointCnt][0] = 0.0f;
        gpSunFlareMgr->aSaturationColors[iPointCnt][1] = 0.0f;
        gpSunFlareMgr->aSaturationColors[iPointCnt][2] = 0.0f;
        gpSunFlareMgr->aSaturationColors[iPointCnt][3] = 0.0f;
        iPointCnt++;
    }
    for (iPoint = 0; iPoint < SUNFLARE_SIDE_STEPS; iPoint++) {
        gpSunFlareMgr->aSaturationVerts[iPointCnt][0] = 1.0f;
        gpSunFlareMgr->aSaturationVerts[iPointCnt][1] = 1.0f - 0.1f * iPoint;
        gpSunFlareMgr->aSaturationVerts[iPointCnt][2] = 1.0f;
        gpSunFlareMgr->aSaturationVerts[iPointCnt][3] = 1.0f;
        gpSunFlareMgr->aSaturationColors[iPointCnt][0] = 0.0f;
        gpSunFlareMgr->aSaturationColors[iPointCnt][1] = 0.0f;
        gpSunFlareMgr->aSaturationColors[iPointCnt][2] = 0.0f;
        gpSunFlareMgr->aSaturationColors[iPointCnt][3] = 0.0f;
        iPointCnt++;
    }
    for (iPoint = 0; iPoint < SUNFLARE_SIDE_STEPS; iPoint++) {
        gpSunFlareMgr->aSaturationVerts[iPointCnt][0] = 1.0f - 0.1f * iPoint;
        gpSunFlareMgr->aSaturationVerts[iPointCnt][1] = 0.0f;
        gpSunFlareMgr->aSaturationVerts[iPointCnt][2] = 1.0f;
        gpSunFlareMgr->aSaturationVerts[iPointCnt][3] = 1.0f;
        gpSunFlareMgr->aSaturationColors[iPointCnt][0] = 0.0f;
        gpSunFlareMgr->aSaturationColors[iPointCnt][1] = 0.0f;
        gpSunFlareMgr->aSaturationColors[iPointCnt][2] = 0.0f;
        gpSunFlareMgr->aSaturationColors[iPointCnt][3] = 0.0f;
        iPointCnt++;
    }
    for (iPoint = 0; iPoint < SUNFLARE_SIDE_STEPS; iPoint++) {
        gpSunFlareMgr->aSaturationVerts[iPointCnt][0] = 0.0f;
        gpSunFlareMgr->aSaturationVerts[iPointCnt][1] = 0.1f * iPoint;
        gpSunFlareMgr->aSaturationVerts[iPointCnt][2] = 1.0f;
        gpSunFlareMgr->aSaturationVerts[iPointCnt][3] = 1.0f;
        gpSunFlareMgr->aSaturationColors[iPointCnt][0] = 0.0f;
        gpSunFlareMgr->aSaturationColors[iPointCnt][1] = 0.0f;
        gpSunFlareMgr->aSaturationColors[iPointCnt][2] = 0.0f;
        gpSunFlareMgr->aSaturationColors[iPointCnt][3] = 0.0f;
        iPointCnt++;
    }
    LLMath_CopyVec(gpSunFlareMgr->aSaturationVerts[1], gpSunFlareMgr->aSaturationVerts[iPointCnt]);
    LLMath_CopyVec(gpSunFlareMgr->aSaturationColors[1], gpSunFlareMgr->aSaturationColors[iPointCnt]);
    gpSunFlareMgr->nUnreadNumSaturationVerts = iPointCnt + 1;
}

// Sets the sun flare up, and on, for the given number of views, with a pale yellow sun until a
// course sets its own.
void SF_vInitModule(s32 iNumberOfViewports_p) {
    s32 iList;
    s32 iDesc;
    s32 iViewport;
    SF_SSunFlareListForSun* spSunFlareListForSun;
    SF_SSunFlareDesc* spSunFlareDesc;
    SF_SSunFlareViewportInfo* spSunFlareViewportInfo;
    f32 xSunColor[4];
    f32 xSunPos[4];

    SF_vPlatformInit();
    gpSunFlareMgr->fUnread1 = 0.0f;
    gpSunFlareMgr->fUnread2 = 1.0f;
    gpSunFlareMgr->pSunLists = gSunFlareSunLists;
    gpSunFlareMgr->pUnreadGlowLists = gSunFlareGlowLists;
    gpSunFlareMgr->pUnreadFlareLists = gSunFlareFlareLists;
    for (iList = 0; iList < SUNFLARE_NUM_LISTS; iList++) {
        gpSunFlareMgr->aMaxSunRadii[iList] = 0.0f;
        spSunFlareListForSun = &gpSunFlareMgr->pSunLists[iList];
        spSunFlareDesc = spSunFlareListForSun->aDescs;
        for (iDesc = 0; iDesc < spSunFlareListForSun->nNumDescs; iDesc++, spSunFlareDesc++) {
            if (gpSunFlareMgr->aMaxSunRadii[iList] < spSunFlareDesc->fOuterRadius) {
                gpSunFlareMgr->aMaxSunRadii[iList] = spSunFlareDesc->fOuterRadius;
            }
        }
    }
    SF_vBuildSaturationPolys();
    gpSunFlareMgr->nNumViewports = iNumberOfViewports_p;
    for (iViewport = 0; iViewport < iNumberOfViewports_p; iViewport++) {
        spSunFlareViewportInfo = &gpSunFlareMgr->viewportInfo[iViewport];
        SF_vPlatformVPInit(iViewport, spSunFlareViewportInfo);
        spSunFlareViewportInfo->aUnreadZBufferCoverages[0] = 0.0f;
        spSunFlareViewportInfo->aUnreadZBufferCoverages[1] = 0.0f;
        spSunFlareViewportInfo->bUnread = 1;
    }
    SF_vEnableSunFlare(1);
    SF_vSetFlareType(1);
    xSunColor[0] = 0.8f;
    xSunColor[1] = 0.8f;
    xSunColor[2] = 0.4f;
    xSunColor[3] = 1.0f;
    xSunPos[0] = 0.0f;
    xSunPos[1] = 150.0f;
    xSunPos[2] = -400.0f;
    xSunPos[3] = 1.0f;
    SF_vSetSunColor(xSunColor);
    SF_vSetSunPosition(xSunPos);
}

void SF_vCloseModule(void) {
    s32 iViewport;

    SF_vPlatformClose();
    for (iViewport = 0; iViewport < gpSunFlareMgr->nNumViewports; iViewport++) {
        SF_vPlatformVPClose(iViewport, &gpSunFlareMgr->viewportInfo[iViewport]);
    }
}

// Calls SF_vStoreZBufferZone, which does nothing on the GameCube, for every view.
void SF_vDownloadZBufferData(void) {
    s32 iViewport;

    if (gpSunFlareMgr->bEnabled) {
        for (iViewport = 0; iViewport < gpSunFlareMgr->nNumViewports; iViewport++) {
            SF_vStoreZBufferZone(iViewport);
        }
    }
}

// A view's update: finds the sun on the view's screen, works out how much of it shows from the depth
// copy made three frames ago, and copies the depth round it for three frames on. The sizes it reads
// first, and the answer, are not used.
void SF_vUpdateSunFlare(s32 iViewportID) {
    VM_SViewport* pViewport;
    FB_SFrameBuffer* pFrameBuffer;
    SF_SSunFlareMgr* pMgr;
    SF_SSunFlareViewportInfo* spSunFlareViewportInfo;

    pViewport = RC_spGetCurrentRenderCtxViewport();
    pFrameBuffer = RC_spGetCurrentRenderCtxFrameBuffer();
    RC_spGetCurrentRenderCtxCamera();
    FB_fGetFrameBufferWidth(pFrameBuffer);
    VM_fGetViewportWidth(pViewport);
    FB_fGetFrameBufferHeight(pFrameBuffer);
    VM_fGetViewportHeight(pViewport);
    pMgr = gpSunFlareMgr;
    if (pMgr->bEnabled) {
        spSunFlareViewportInfo = &pMgr->viewportInfo[iViewportID];
        spSunFlareViewportInfo->bUnreadSunInFront = RC_vComputeRenderCtxWorldToPrimitiveCoordinate(
                ViewController_GetRenderContext(iViewportID), pMgr->vSunPosition,
                &spSunFlareViewportInfo->fSunX, &spSunFlareViewportInfo->fSunY,
                &spSunFlareViewportInfo->fSunZ);
        spSunFlareViewportInfo->aUnreadZBufferCoverages[1 - (gDispFrameCount & 1)] =
                SF_fComputeZBufferCoverage(iViewportID, spSunFlareViewportInfo);
        SF_vCopyZBufferZone(iViewportID);
    }
}

void ColGlow_AddGlowToCurrentListWithSortingInfo(f32* center, u32 rgba0, u32 rgba1, f32 radius0, f32 radius1,
                                                 u32 glowType, f32 roll, u8 noZtest, u8 boZSorting) {
    TGlowDef* pGD;

    if (gpCurrentGlowList->nCount < GLOW_MAX_QUEUED) {
        pGD = &gpCurrentGlowList->aGlows[gpCurrentGlowList->nCount++];
        pGD->rgba0 = rgba0;
        pGD->rgba1 = rgba1;
        LLMath_CopyVec(center, pGD->center);
        pGD->radius0 = radius0;
        pGD->radius1 = radius1;
        pGD->roll = roll;
        pGD->noZtest = noZtest;
        pGD->nUnreadZSorting = boZSorting;
        pGD->glowType = glowType;
    }
}

static void SF_vEnableSunFlare(u8 boEnable_p) {
    gpSunFlareMgr->bEnabled = boEnable_p;
}
