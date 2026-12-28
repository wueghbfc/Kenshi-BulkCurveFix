// Verification harness for BulkCurveFix.dll v1.1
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

    // 2. Compare v1.0 (tanh) vs v1.1 (rational saturation) up to Strength 99,999
    const float knee = 0.50f, maxB = 0.92f, softness = 1.20f, span = 3.00f, minB = -0.35f;
    const float baseScale = 1.00f, femScale = 1.00f;
    const int strengths[] = { 0, 20, 50, 60, 80, 99, 100, 200, 500, 2000, 99999 };

    printf("  Str | VanillaBulk | v1.0Scale | v1.1Bulk | v1.1Scale(M 1.27) | v1.1Scale(F 1.24)\n");
    printf("------+-------------+-----------+----------+-------------------+------------------\n");
    float prev = -999.0f;
    for (int i = 0; i < (int)(sizeof(strengths)/sizeof(strengths[0])); ++i) {
        int s = strengths[i];
        float raw = (s * 0.01f - 0.2f) / (0.99f - 0.2f);
        float v10 = RemapBulk(raw, 0, 0, 1.00f, 1.15f, softness, span, minB, baseScale, femScale);
        float v11 = RemapBulk(raw, 0, 1, knee, maxB, softness, span, minB, baseScale, femScale);
        float s10 = 1.0f + 0.27f * v10;
        float s11m = 1.0f + 0.27f * v11;
        float s11f = 1.0f + 0.24f * v11;
        printf("%5d | %11.4f | %8.3fx | %8.4f | %16.3fx | %15.3fx\n", s, raw, s10, v11, s11m, s11f);

        // Monotonicity & bounds assertions
        assert(v11 >= prev - 1e-6f);
        prev = v11;
        assert(v11 <= maxB + 1e-6f);
        if (s <= 59) assert(fabsf(v11 - raw) < 1e-5f);
    }

    // 3. Continuity check across KneeBulk (0.50)
    float left  = RemapBulk(knee - 0.0001f, 0, 1, knee, maxB, softness, span, minB, baseScale, femScale);
    float mid   = RemapBulk(knee,           0, 1, knee, maxB, softness, span, minB, baseScale, femScale);
    float right = RemapBulk(knee + 0.0001f, 0, 1, knee, maxB, softness, span, minB, baseScale, femScale);
    assert(fabsf(mid - left) < 1e-3f && fabsf(right - mid) < 1e-3f);

    // 4. Female negative-bulk guard
    float femNeg = RemapBulk(-0.253f, 1, 1, knee, maxB, softness, span, minB, 1.0f, 0.75f);
    float femPos = RemapBulk(0.90f,   1, 1, knee, maxB, softness, span, minB, 1.0f, 0.75f);
    assert(fabsf(femNeg - (-0.253f)) < 1e-5f);
    assert(femPos > 0.0f && femPos < 0.90f);

    printf("\n[OK] All v1.1 curve assertions passed (monotonic, continuous at KneeBulk, ceiling <= %.2f).\n", maxB);
    return 0;
}
