// Verification harness for BulkCurveFix.dll v1.2
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <math.h>
#include <assert.h>

static float RemapBulk(float rawBulk, int isFemale, int curveMode,
                       float kneeBulk, float maxBulk, float curveSoftness,
                       float span, float minBulk, float baseScale, float femaleScale) {
    if (!isfinite(rawBulk)) return 0.0f;
    float mapped;
    if (rawBulk <= kneeBulk) {
        mapped = rawBulk * baseScale;
    } else {
        float baseKnee = kneeBulk * baseScale;
        float headroom = maxBulk - baseKnee;
        float delta = rawBulk - kneeBulk;
        if (headroom <= 0.0f) {
            mapped = baseKnee;
        } else if (curveMode == 1) {
            float denom = delta + (headroom / baseScale) * curveSoftness;
            mapped = baseKnee + headroom * (delta / denom);
        } else {
            mapped = baseKnee + headroom * tanhf(delta / span);
        }
    }
    if (isFemale && mapped > 0.0f) mapped *= femaleScale;
    if (mapped < minBulk) mapped = minBulk;
    return mapped;
}

int main(void) {
    // 1. LoadLibrary + GetProcAddress on all 3 exported symbols
    HMODULE h = LoadLibraryA("..\\BulkCurveFix.dll");
    if (!h) {
        printf("[FAIL] LoadLibraryA failed (err=%lu)\n", GetLastError());
        return 1;
    }
    FARPROC pStartOgre = GetProcAddress(h, "dllStartPlugin");
    FARPROC pStopOgre  = GetProcAddress(h, "dllStopPlugin");
    FARPROC pStartREK  = GetProcAddress(h, "?startPlugin@@YAXXZ");

    printf("dllStartPlugin       = %p\n", (void*)pStartOgre);
    printf("dllStopPlugin        = %p\n", (void*)pStopOgre);
    printf("?startPlugin@@YAXXZ  = %p\n", (void*)pStartREK);
    if (!pStartOgre || !pStopOgre || !pStartREK) {
        printf("[FAIL] Missing required export!\n");
        FreeLibrary(h);
        return 2;
    }
    FreeLibrary(h);
    printf("[OK] All 3 exports resolved cleanly via LoadLibraryA + GetProcAddress.\n\n");

    // 2. Verify v1.2 natural-proportion rational curve up to Strength 99,999
    const float knee = 0.35f, maxB = 0.50f, softness = 1.50f, span = 3.00f, minB = -0.35f;
    const float baseScale = 0.65f, femScale = 1.00f;
    const int strengths[] = { 0, 20, 48, 60, 80, 100, 200, 500, 99999 };

    printf("  Str | VanillaBulk | v1.2Bulk | Arm/Leg(M 1.27) | Chest/Shldr(1.13) | Waist\n");
    printf("------+-------------+----------+-----------------+-------------------+------\n");
    float prev = -999.0f;
    for (int i = 0; i < (int)(sizeof(strengths)/sizeof(strengths[0])); ++i) {
        int s = strengths[i];
        float raw = (s * 0.01f - 0.2f) / (0.99f - 0.2f);
        float v12 = RemapBulk(raw, 0, 1, knee, maxB, softness, span, minB, baseScale, femScale);
        printf("%5d | %11.4f | %8.4f | %14.3fx | %16.3fx | 1.000x\n",
               s, raw, v12, 1.0f + 0.27f * v12, 1.0f + 0.13f * v12);

        assert(v12 >= prev - 1e-6f);
        prev = v12;
        assert(v12 <= maxB + 1e-6f);
        if (s <= 47) assert(fabsf(v12 - raw * baseScale) < 1e-5f);
    }

    // 3. Continuity check across KneeBulk (0.35)
    float left  = RemapBulk(knee - 0.0001f, 0, 1, knee, maxB, softness, span, minB, baseScale, femScale);
    float mid   = RemapBulk(knee,           0, 1, knee, maxB, softness, span, minB, baseScale, femScale);
    float right = RemapBulk(knee + 0.0001f, 0, 1, knee, maxB, softness, span, minB, baseScale, femScale);
    assert(fabsf(mid - left) < 1e-3f && fabsf(right - mid) < 1e-3f);

    // 4. Female negative-bulk guard
    float femNeg = RemapBulk(-0.253f, 1, 1, knee, maxB, softness, span, minB, baseScale, 0.75f);
    float femPos = RemapBulk(0.50f,   1, 1, knee, maxB, softness, span, minB, baseScale, 0.75f);
    assert(fabsf(femNeg - (-0.253f * baseScale)) < 1e-5f);
    assert(femPos > 0.0f && femPos < 0.50f);

    printf("\n[OK] All v1.2 curve assertions passed (monotonic, continuous at KneeBulk, ceiling <= %.2f).\n", maxB);
    return 0;
}
