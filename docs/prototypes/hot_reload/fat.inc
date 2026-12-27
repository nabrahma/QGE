static float f0(float *a, int n)
{
    float s = 0.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 3.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 2);
    }
    return s;
}
static float f1(float *a, int n)
{
    float s = 1.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 4.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 3);
    }
    return s;
}
static float f2(float *a, int n)
{
    float s = 2.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 5.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 4);
    }
    return s;
}
static float f3(float *a, int n)
{
    float s = 3.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 6.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 5);
    }
    return s;
}
static float f4(float *a, int n)
{
    float s = 4.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 7.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 6);
    }
    return s;
}
static float f5(float *a, int n)
{
    float s = 5.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 8.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 7);
    }
    return s;
}
static float f6(float *a, int n)
{
    float s = 6.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 9.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 8);
    }
    return s;
}
static float f7(float *a, int n)
{
    float s = 7.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 10.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 2);
    }
    return s;
}
static float f8(float *a, int n)
{
    float s = 8.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 11.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 3);
    }
    return s;
}
static float f9(float *a, int n)
{
    float s = 9.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 12.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 4);
    }
    return s;
}
static float f10(float *a, int n)
{
    float s = 10.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 13.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 5);
    }
    return s;
}
static float f11(float *a, int n)
{
    float s = 11.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 14.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 6);
    }
    return s;
}
static float f12(float *a, int n)
{
    float s = 12.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 15.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 7);
    }
    return s;
}
static float f13(float *a, int n)
{
    float s = 13.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 16.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 8);
    }
    return s;
}
static float f14(float *a, int n)
{
    float s = 14.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 17.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 2);
    }
    return s;
}
static float f15(float *a, int n)
{
    float s = 15.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 18.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 3);
    }
    return s;
}
static float f16(float *a, int n)
{
    float s = 16.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 19.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 4);
    }
    return s;
}
static float f17(float *a, int n)
{
    float s = 17.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 20.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 5);
    }
    return s;
}
static float f18(float *a, int n)
{
    float s = 18.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 21.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 6);
    }
    return s;
}
static float f19(float *a, int n)
{
    float s = 19.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 22.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 7);
    }
    return s;
}
static float f20(float *a, int n)
{
    float s = 20.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 23.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 8);
    }
    return s;
}
static float f21(float *a, int n)
{
    float s = 21.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 24.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 2);
    }
    return s;
}
static float f22(float *a, int n)
{
    float s = 22.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 25.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 3);
    }
    return s;
}
static float f23(float *a, int n)
{
    float s = 23.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 26.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 4);
    }
    return s;
}
static float f24(float *a, int n)
{
    float s = 24.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 27.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 5);
    }
    return s;
}
static float f25(float *a, int n)
{
    float s = 25.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 28.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 6);
    }
    return s;
}
static float f26(float *a, int n)
{
    float s = 26.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 29.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 7);
    }
    return s;
}
static float f27(float *a, int n)
{
    float s = 27.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 30.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 8);
    }
    return s;
}
static float f28(float *a, int n)
{
    float s = 28.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 31.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 2);
    }
    return s;
}
static float f29(float *a, int n)
{
    float s = 29.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 32.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 3);
    }
    return s;
}
static float f30(float *a, int n)
{
    float s = 30.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 33.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 4);
    }
    return s;
}
static float f31(float *a, int n)
{
    float s = 31.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 34.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 5);
    }
    return s;
}
static float f32(float *a, int n)
{
    float s = 32.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 35.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 6);
    }
    return s;
}
static float f33(float *a, int n)
{
    float s = 33.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 36.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 7);
    }
    return s;
}
static float f34(float *a, int n)
{
    float s = 34.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 37.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 8);
    }
    return s;
}
static float f35(float *a, int n)
{
    float s = 35.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 38.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 2);
    }
    return s;
}
static float f36(float *a, int n)
{
    float s = 36.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 39.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 3);
    }
    return s;
}
static float f37(float *a, int n)
{
    float s = 37.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 40.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 4);
    }
    return s;
}
static float f38(float *a, int n)
{
    float s = 38.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 41.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 5);
    }
    return s;
}
static float f39(float *a, int n)
{
    float s = 39.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 42.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 6);
    }
    return s;
}
static float f40(float *a, int n)
{
    float s = 40.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 43.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 7);
    }
    return s;
}
static float f41(float *a, int n)
{
    float s = 41.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 44.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 8);
    }
    return s;
}
static float f42(float *a, int n)
{
    float s = 42.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 45.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 2);
    }
    return s;
}
static float f43(float *a, int n)
{
    float s = 43.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 46.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 3);
    }
    return s;
}
static float f44(float *a, int n)
{
    float s = 44.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 47.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 4);
    }
    return s;
}
static float f45(float *a, int n)
{
    float s = 45.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 48.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 5);
    }
    return s;
}
static float f46(float *a, int n)
{
    float s = 46.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 49.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 6);
    }
    return s;
}
static float f47(float *a, int n)
{
    float s = 47.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 50.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 7);
    }
    return s;
}
static float f48(float *a, int n)
{
    float s = 48.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 51.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 8);
    }
    return s;
}
static float f49(float *a, int n)
{
    float s = 49.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 52.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 2);
    }
    return s;
}
static float f50(float *a, int n)
{
    float s = 50.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 53.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 3);
    }
    return s;
}
static float f51(float *a, int n)
{
    float s = 51.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 54.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 4);
    }
    return s;
}
static float f52(float *a, int n)
{
    float s = 52.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 55.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 5);
    }
    return s;
}
static float f53(float *a, int n)
{
    float s = 53.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 56.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 6);
    }
    return s;
}
static float f54(float *a, int n)
{
    float s = 54.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 57.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 7);
    }
    return s;
}
static float f55(float *a, int n)
{
    float s = 55.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 58.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 8);
    }
    return s;
}
static float f56(float *a, int n)
{
    float s = 56.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 59.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 2);
    }
    return s;
}
static float f57(float *a, int n)
{
    float s = 57.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 60.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 3);
    }
    return s;
}
static float f58(float *a, int n)
{
    float s = 58.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 61.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 4);
    }
    return s;
}
static float f59(float *a, int n)
{
    float s = 59.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 62.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 5);
    }
    return s;
}
static float f60(float *a, int n)
{
    float s = 60.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 63.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 6);
    }
    return s;
}
static float f61(float *a, int n)
{
    float s = 61.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 64.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 7);
    }
    return s;
}
static float f62(float *a, int n)
{
    float s = 62.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 65.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 8);
    }
    return s;
}
static float f63(float *a, int n)
{
    float s = 63.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 66.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 2);
    }
    return s;
}
static float f64(float *a, int n)
{
    float s = 64.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 67.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 3);
    }
    return s;
}
static float f65(float *a, int n)
{
    float s = 65.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 68.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 4);
    }
    return s;
}
static float f66(float *a, int n)
{
    float s = 66.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 69.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 5);
    }
    return s;
}
static float f67(float *a, int n)
{
    float s = 67.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 70.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 6);
    }
    return s;
}
static float f68(float *a, int n)
{
    float s = 68.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 71.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 7);
    }
    return s;
}
static float f69(float *a, int n)
{
    float s = 69.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 72.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 8);
    }
    return s;
}
static float f70(float *a, int n)
{
    float s = 70.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 73.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 2);
    }
    return s;
}
static float f71(float *a, int n)
{
    float s = 71.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 74.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 3);
    }
    return s;
}
static float f72(float *a, int n)
{
    float s = 72.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 75.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 4);
    }
    return s;
}
static float f73(float *a, int n)
{
    float s = 73.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 76.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 5);
    }
    return s;
}
static float f74(float *a, int n)
{
    float s = 74.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 77.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 6);
    }
    return s;
}
static float f75(float *a, int n)
{
    float s = 75.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 78.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 7);
    }
    return s;
}
static float f76(float *a, int n)
{
    float s = 76.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 79.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 8);
    }
    return s;
}
static float f77(float *a, int n)
{
    float s = 77.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 80.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 2);
    }
    return s;
}
static float f78(float *a, int n)
{
    float s = 78.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 81.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 3);
    }
    return s;
}
static float f79(float *a, int n)
{
    float s = 79.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 82.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 4);
    }
    return s;
}
static float f80(float *a, int n)
{
    float s = 80.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 83.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 5);
    }
    return s;
}
static float f81(float *a, int n)
{
    float s = 81.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 84.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 6);
    }
    return s;
}
static float f82(float *a, int n)
{
    float s = 82.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 85.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 7);
    }
    return s;
}
static float f83(float *a, int n)
{
    float s = 83.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 86.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 8);
    }
    return s;
}
static float f84(float *a, int n)
{
    float s = 84.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 87.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 2);
    }
    return s;
}
static float f85(float *a, int n)
{
    float s = 85.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 88.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 3);
    }
    return s;
}
static float f86(float *a, int n)
{
    float s = 86.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 89.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 4);
    }
    return s;
}
static float f87(float *a, int n)
{
    float s = 87.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 90.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 5);
    }
    return s;
}
static float f88(float *a, int n)
{
    float s = 88.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 91.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 6);
    }
    return s;
}
static float f89(float *a, int n)
{
    float s = 89.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 92.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 7);
    }
    return s;
}
static float f90(float *a, int n)
{
    float s = 90.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 93.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 8);
    }
    return s;
}
static float f91(float *a, int n)
{
    float s = 91.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 94.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 2);
    }
    return s;
}
static float f92(float *a, int n)
{
    float s = 92.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 95.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 3);
    }
    return s;
}
static float f93(float *a, int n)
{
    float s = 93.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 96.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 4);
    }
    return s;
}
static float f94(float *a, int n)
{
    float s = 94.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 97.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 5);
    }
    return s;
}
static float f95(float *a, int n)
{
    float s = 95.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 98.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 6);
    }
    return s;
}
static float f96(float *a, int n)
{
    float s = 96.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 99.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 7);
    }
    return s;
}
static float f97(float *a, int n)
{
    float s = 97.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 100.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 8);
    }
    return s;
}
static float f98(float *a, int n)
{
    float s = 98.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 101.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 2);
    }
    return s;
}
static float f99(float *a, int n)
{
    float s = 99.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 102.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 3);
    }
    return s;
}
static float f100(float *a, int n)
{
    float s = 100.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 103.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 4);
    }
    return s;
}
static float f101(float *a, int n)
{
    float s = 101.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 104.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 5);
    }
    return s;
}
static float f102(float *a, int n)
{
    float s = 102.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 105.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 6);
    }
    return s;
}
static float f103(float *a, int n)
{
    float s = 103.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 106.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 7);
    }
    return s;
}
static float f104(float *a, int n)
{
    float s = 104.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 107.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 8);
    }
    return s;
}
static float f105(float *a, int n)
{
    float s = 105.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 108.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 2);
    }
    return s;
}
static float f106(float *a, int n)
{
    float s = 106.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 109.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 3);
    }
    return s;
}
static float f107(float *a, int n)
{
    float s = 107.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 110.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 4);
    }
    return s;
}
static float f108(float *a, int n)
{
    float s = 108.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 111.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 5);
    }
    return s;
}
static float f109(float *a, int n)
{
    float s = 109.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 112.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 6);
    }
    return s;
}
static float f110(float *a, int n)
{
    float s = 110.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 113.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 7);
    }
    return s;
}
static float f111(float *a, int n)
{
    float s = 111.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 114.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 8);
    }
    return s;
}
static float f112(float *a, int n)
{
    float s = 112.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 115.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 2);
    }
    return s;
}
static float f113(float *a, int n)
{
    float s = 113.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 116.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 3);
    }
    return s;
}
static float f114(float *a, int n)
{
    float s = 114.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 117.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 4);
    }
    return s;
}
static float f115(float *a, int n)
{
    float s = 115.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 118.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 5);
    }
    return s;
}
static float f116(float *a, int n)
{
    float s = 116.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 119.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 6);
    }
    return s;
}
static float f117(float *a, int n)
{
    float s = 117.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 120.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 7);
    }
    return s;
}
static float f118(float *a, int n)
{
    float s = 118.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 121.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 8);
    }
    return s;
}
static float f119(float *a, int n)
{
    float s = 119.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 122.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 2);
    }
    return s;
}
static float f120(float *a, int n)
{
    float s = 120.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 123.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 3);
    }
    return s;
}
static float f121(float *a, int n)
{
    float s = 121.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 124.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 4);
    }
    return s;
}
static float f122(float *a, int n)
{
    float s = 122.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 125.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 5);
    }
    return s;
}
static float f123(float *a, int n)
{
    float s = 123.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 126.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 6);
    }
    return s;
}
static float f124(float *a, int n)
{
    float s = 124.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 127.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 7);
    }
    return s;
}
static float f125(float *a, int n)
{
    float s = 125.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 128.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 8);
    }
    return s;
}
static float f126(float *a, int n)
{
    float s = 126.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 129.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 2);
    }
    return s;
}
static float f127(float *a, int n)
{
    float s = 127.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 130.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 3);
    }
    return s;
}
static float f128(float *a, int n)
{
    float s = 128.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 131.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 4);
    }
    return s;
}
static float f129(float *a, int n)
{
    float s = 129.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 132.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 5);
    }
    return s;
}
static float f130(float *a, int n)
{
    float s = 130.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 133.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 6);
    }
    return s;
}
static float f131(float *a, int n)
{
    float s = 131.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 134.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 7);
    }
    return s;
}
static float f132(float *a, int n)
{
    float s = 132.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 135.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 8);
    }
    return s;
}
static float f133(float *a, int n)
{
    float s = 133.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 136.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 2);
    }
    return s;
}
static float f134(float *a, int n)
{
    float s = 134.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 137.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 3);
    }
    return s;
}
static float f135(float *a, int n)
{
    float s = 135.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 138.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 4);
    }
    return s;
}
static float f136(float *a, int n)
{
    float s = 136.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 139.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 5);
    }
    return s;
}
static float f137(float *a, int n)
{
    float s = 137.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 140.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 6);
    }
    return s;
}
static float f138(float *a, int n)
{
    float s = 138.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 141.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 7);
    }
    return s;
}
static float f139(float *a, int n)
{
    float s = 139.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 142.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 8);
    }
    return s;
}
static float f140(float *a, int n)
{
    float s = 140.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 143.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 2);
    }
    return s;
}
static float f141(float *a, int n)
{
    float s = 141.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 144.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 3);
    }
    return s;
}
static float f142(float *a, int n)
{
    float s = 142.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 145.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 4);
    }
    return s;
}
static float f143(float *a, int n)
{
    float s = 143.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 146.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 5);
    }
    return s;
}
static float f144(float *a, int n)
{
    float s = 144.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 147.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 6);
    }
    return s;
}
static float f145(float *a, int n)
{
    float s = 145.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 148.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 7);
    }
    return s;
}
static float f146(float *a, int n)
{
    float s = 146.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 149.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 8);
    }
    return s;
}
static float f147(float *a, int n)
{
    float s = 147.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 150.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 2);
    }
    return s;
}
static float f148(float *a, int n)
{
    float s = 148.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 151.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 3);
    }
    return s;
}
static float f149(float *a, int n)
{
    float s = 149.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 152.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 4);
    }
    return s;
}
static float f150(float *a, int n)
{
    float s = 150.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 153.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 5);
    }
    return s;
}
static float f151(float *a, int n)
{
    float s = 151.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 154.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 6);
    }
    return s;
}
static float f152(float *a, int n)
{
    float s = 152.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 155.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 7);
    }
    return s;
}
static float f153(float *a, int n)
{
    float s = 153.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 156.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 8);
    }
    return s;
}
static float f154(float *a, int n)
{
    float s = 154.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 157.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 2);
    }
    return s;
}
static float f155(float *a, int n)
{
    float s = 155.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 158.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 3);
    }
    return s;
}
static float f156(float *a, int n)
{
    float s = 156.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 159.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 4);
    }
    return s;
}
static float f157(float *a, int n)
{
    float s = 157.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 160.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 5);
    }
    return s;
}
static float f158(float *a, int n)
{
    float s = 158.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 161.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 6);
    }
    return s;
}
static float f159(float *a, int n)
{
    float s = 159.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 162.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 7);
    }
    return s;
}
static float f160(float *a, int n)
{
    float s = 160.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 163.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 8);
    }
    return s;
}
static float f161(float *a, int n)
{
    float s = 161.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 164.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 2);
    }
    return s;
}
static float f162(float *a, int n)
{
    float s = 162.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 165.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 3);
    }
    return s;
}
static float f163(float *a, int n)
{
    float s = 163.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 166.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 4);
    }
    return s;
}
static float f164(float *a, int n)
{
    float s = 164.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 167.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 5);
    }
    return s;
}
static float f165(float *a, int n)
{
    float s = 165.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 168.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 6);
    }
    return s;
}
static float f166(float *a, int n)
{
    float s = 166.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 169.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 7);
    }
    return s;
}
static float f167(float *a, int n)
{
    float s = 167.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 170.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 8);
    }
    return s;
}
static float f168(float *a, int n)
{
    float s = 168.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 171.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 2);
    }
    return s;
}
static float f169(float *a, int n)
{
    float s = 169.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 172.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 3);
    }
    return s;
}
static float f170(float *a, int n)
{
    float s = 170.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 173.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 4);
    }
    return s;
}
static float f171(float *a, int n)
{
    float s = 171.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 174.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 5);
    }
    return s;
}
static float f172(float *a, int n)
{
    float s = 172.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 175.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 6);
    }
    return s;
}
static float f173(float *a, int n)
{
    float s = 173.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 176.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 7);
    }
    return s;
}
static float f174(float *a, int n)
{
    float s = 174.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 177.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 8);
    }
    return s;
}
static float f175(float *a, int n)
{
    float s = 175.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 178.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 2);
    }
    return s;
}
static float f176(float *a, int n)
{
    float s = 176.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 179.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 3);
    }
    return s;
}
static float f177(float *a, int n)
{
    float s = 177.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 180.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 4);
    }
    return s;
}
static float f178(float *a, int n)
{
    float s = 178.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 181.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 5);
    }
    return s;
}
static float f179(float *a, int n)
{
    float s = 179.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 182.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 6);
    }
    return s;
}
static float f180(float *a, int n)
{
    float s = 180.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 183.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 7);
    }
    return s;
}
static float f181(float *a, int n)
{
    float s = 181.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 184.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 8);
    }
    return s;
}
static float f182(float *a, int n)
{
    float s = 182.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 185.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 2);
    }
    return s;
}
static float f183(float *a, int n)
{
    float s = 183.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 186.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 3);
    }
    return s;
}
static float f184(float *a, int n)
{
    float s = 184.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 187.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 4);
    }
    return s;
}
static float f185(float *a, int n)
{
    float s = 185.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 188.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 5);
    }
    return s;
}
static float f186(float *a, int n)
{
    float s = 186.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 189.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 6);
    }
    return s;
}
static float f187(float *a, int n)
{
    float s = 187.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 190.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 7);
    }
    return s;
}
static float f188(float *a, int n)
{
    float s = 188.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 191.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 8);
    }
    return s;
}
static float f189(float *a, int n)
{
    float s = 189.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 192.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 2);
    }
    return s;
}
static float f190(float *a, int n)
{
    float s = 190.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 193.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 3);
    }
    return s;
}
static float f191(float *a, int n)
{
    float s = 191.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 194.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 4);
    }
    return s;
}
static float f192(float *a, int n)
{
    float s = 192.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 195.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 5);
    }
    return s;
}
static float f193(float *a, int n)
{
    float s = 193.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 196.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 6);
    }
    return s;
}
static float f194(float *a, int n)
{
    float s = 194.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 197.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 7);
    }
    return s;
}
static float f195(float *a, int n)
{
    float s = 195.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 198.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 8);
    }
    return s;
}
static float f196(float *a, int n)
{
    float s = 196.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 199.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 2);
    }
    return s;
}
static float f197(float *a, int n)
{
    float s = 197.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 200.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 3);
    }
    return s;
}
static float f198(float *a, int n)
{
    float s = 198.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 201.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 4);
    }
    return s;
}
static float f199(float *a, int n)
{
    float s = 199.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 202.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 5);
    }
    return s;
}
static float f200(float *a, int n)
{
    float s = 200.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 203.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 6);
    }
    return s;
}
static float f201(float *a, int n)
{
    float s = 201.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 204.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 7);
    }
    return s;
}
static float f202(float *a, int n)
{
    float s = 202.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 205.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 8);
    }
    return s;
}
static float f203(float *a, int n)
{
    float s = 203.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 206.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 2);
    }
    return s;
}
static float f204(float *a, int n)
{
    float s = 204.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 207.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 3);
    }
    return s;
}
static float f205(float *a, int n)
{
    float s = 205.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 208.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 4);
    }
    return s;
}
static float f206(float *a, int n)
{
    float s = 206.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 209.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 5);
    }
    return s;
}
static float f207(float *a, int n)
{
    float s = 207.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 210.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 6);
    }
    return s;
}
static float f208(float *a, int n)
{
    float s = 208.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 211.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 7);
    }
    return s;
}
static float f209(float *a, int n)
{
    float s = 209.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 212.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 8);
    }
    return s;
}
static float f210(float *a, int n)
{
    float s = 210.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 213.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 2);
    }
    return s;
}
static float f211(float *a, int n)
{
    float s = 211.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 214.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 3);
    }
    return s;
}
static float f212(float *a, int n)
{
    float s = 212.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 215.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 4);
    }
    return s;
}
static float f213(float *a, int n)
{
    float s = 213.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 216.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 5);
    }
    return s;
}
static float f214(float *a, int n)
{
    float s = 214.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 217.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 6);
    }
    return s;
}
static float f215(float *a, int n)
{
    float s = 215.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 218.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 7);
    }
    return s;
}
static float f216(float *a, int n)
{
    float s = 216.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 219.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 8);
    }
    return s;
}
static float f217(float *a, int n)
{
    float s = 217.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 220.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 2);
    }
    return s;
}
static float f218(float *a, int n)
{
    float s = 218.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 221.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 3);
    }
    return s;
}
static float f219(float *a, int n)
{
    float s = 219.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 222.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 4);
    }
    return s;
}
static float f220(float *a, int n)
{
    float s = 220.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 223.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 5);
    }
    return s;
}
static float f221(float *a, int n)
{
    float s = 221.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 224.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 6);
    }
    return s;
}
static float f222(float *a, int n)
{
    float s = 222.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 225.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 7);
    }
    return s;
}
static float f223(float *a, int n)
{
    float s = 223.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 226.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 8);
    }
    return s;
}
static float f224(float *a, int n)
{
    float s = 224.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 227.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 2);
    }
    return s;
}
static float f225(float *a, int n)
{
    float s = 225.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 228.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 3);
    }
    return s;
}
static float f226(float *a, int n)
{
    float s = 226.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 229.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 4);
    }
    return s;
}
static float f227(float *a, int n)
{
    float s = 227.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 230.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 5);
    }
    return s;
}
static float f228(float *a, int n)
{
    float s = 228.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 231.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 6);
    }
    return s;
}
static float f229(float *a, int n)
{
    float s = 229.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 232.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 7);
    }
    return s;
}
static float f230(float *a, int n)
{
    float s = 230.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 233.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 8);
    }
    return s;
}
static float f231(float *a, int n)
{
    float s = 231.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 234.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 2);
    }
    return s;
}
static float f232(float *a, int n)
{
    float s = 232.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 235.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 3);
    }
    return s;
}
static float f233(float *a, int n)
{
    float s = 233.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 236.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 4);
    }
    return s;
}
static float f234(float *a, int n)
{
    float s = 234.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 237.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 5);
    }
    return s;
}
static float f235(float *a, int n)
{
    float s = 235.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 238.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 6);
    }
    return s;
}
static float f236(float *a, int n)
{
    float s = 236.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 239.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 7);
    }
    return s;
}
static float f237(float *a, int n)
{
    float s = 237.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 240.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 8);
    }
    return s;
}
static float f238(float *a, int n)
{
    float s = 238.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 241.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 2);
    }
    return s;
}
static float f239(float *a, int n)
{
    float s = 239.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 242.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 3);
    }
    return s;
}
static float f240(float *a, int n)
{
    float s = 240.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 243.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 4);
    }
    return s;
}
static float f241(float *a, int n)
{
    float s = 241.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 244.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 5);
    }
    return s;
}
static float f242(float *a, int n)
{
    float s = 242.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 245.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 6);
    }
    return s;
}
static float f243(float *a, int n)
{
    float s = 243.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 246.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 7);
    }
    return s;
}
static float f244(float *a, int n)
{
    float s = 244.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 247.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 8);
    }
    return s;
}
static float f245(float *a, int n)
{
    float s = 245.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 248.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 2);
    }
    return s;
}
static float f246(float *a, int n)
{
    float s = 246.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 249.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 3);
    }
    return s;
}
static float f247(float *a, int n)
{
    float s = 247.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 250.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 4);
    }
    return s;
}
static float f248(float *a, int n)
{
    float s = 248.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 251.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 5);
    }
    return s;
}
static float f249(float *a, int n)
{
    float s = 249.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 252.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 6);
    }
    return s;
}
static float f250(float *a, int n)
{
    float s = 250.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 253.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 7);
    }
    return s;
}
static float f251(float *a, int n)
{
    float s = 251.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 254.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 8);
    }
    return s;
}
static float f252(float *a, int n)
{
    float s = 252.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 255.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 2);
    }
    return s;
}
static float f253(float *a, int n)
{
    float s = 253.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 256.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 3);
    }
    return s;
}
static float f254(float *a, int n)
{
    float s = 254.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 257.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 4);
    }
    return s;
}
static float f255(float *a, int n)
{
    float s = 255.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 258.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 5);
    }
    return s;
}
static float f256(float *a, int n)
{
    float s = 256.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 259.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 6);
    }
    return s;
}
static float f257(float *a, int n)
{
    float s = 257.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 260.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 7);
    }
    return s;
}
static float f258(float *a, int n)
{
    float s = 258.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 261.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 8);
    }
    return s;
}
static float f259(float *a, int n)
{
    float s = 259.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 262.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 2);
    }
    return s;
}
static float f260(float *a, int n)
{
    float s = 260.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 263.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 3);
    }
    return s;
}
static float f261(float *a, int n)
{
    float s = 261.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 264.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 4);
    }
    return s;
}
static float f262(float *a, int n)
{
    float s = 262.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 265.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 5);
    }
    return s;
}
static float f263(float *a, int n)
{
    float s = 263.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 266.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 6);
    }
    return s;
}
static float f264(float *a, int n)
{
    float s = 264.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 267.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 7);
    }
    return s;
}
static float f265(float *a, int n)
{
    float s = 265.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 268.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 8);
    }
    return s;
}
static float f266(float *a, int n)
{
    float s = 266.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 269.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 2);
    }
    return s;
}
static float f267(float *a, int n)
{
    float s = 267.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 270.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 3);
    }
    return s;
}
static float f268(float *a, int n)
{
    float s = 268.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 271.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 4);
    }
    return s;
}
static float f269(float *a, int n)
{
    float s = 269.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 272.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 5);
    }
    return s;
}
static float f270(float *a, int n)
{
    float s = 270.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 273.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 6);
    }
    return s;
}
static float f271(float *a, int n)
{
    float s = 271.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 274.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 7);
    }
    return s;
}
static float f272(float *a, int n)
{
    float s = 272.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 275.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 8);
    }
    return s;
}
static float f273(float *a, int n)
{
    float s = 273.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 276.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 2);
    }
    return s;
}
static float f274(float *a, int n)
{
    float s = 274.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 277.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 3);
    }
    return s;
}
static float f275(float *a, int n)
{
    float s = 275.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 278.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 4);
    }
    return s;
}
static float f276(float *a, int n)
{
    float s = 276.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 279.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 5);
    }
    return s;
}
static float f277(float *a, int n)
{
    float s = 277.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 280.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 6);
    }
    return s;
}
static float f278(float *a, int n)
{
    float s = 278.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 281.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 7);
    }
    return s;
}
static float f279(float *a, int n)
{
    float s = 279.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 282.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 8);
    }
    return s;
}
static float f280(float *a, int n)
{
    float s = 280.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 283.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 2);
    }
    return s;
}
static float f281(float *a, int n)
{
    float s = 281.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 284.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 3);
    }
    return s;
}
static float f282(float *a, int n)
{
    float s = 282.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 285.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 4);
    }
    return s;
}
static float f283(float *a, int n)
{
    float s = 283.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 286.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 5);
    }
    return s;
}
static float f284(float *a, int n)
{
    float s = 284.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 287.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 6);
    }
    return s;
}
static float f285(float *a, int n)
{
    float s = 285.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 288.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 7);
    }
    return s;
}
static float f286(float *a, int n)
{
    float s = 286.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 289.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 8);
    }
    return s;
}
static float f287(float *a, int n)
{
    float s = 287.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 290.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 2);
    }
    return s;
}
static float f288(float *a, int n)
{
    float s = 288.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 291.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 3);
    }
    return s;
}
static float f289(float *a, int n)
{
    float s = 289.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 292.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 4);
    }
    return s;
}
static float f290(float *a, int n)
{
    float s = 290.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 293.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 5);
    }
    return s;
}
static float f291(float *a, int n)
{
    float s = 291.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 294.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 6);
    }
    return s;
}
static float f292(float *a, int n)
{
    float s = 292.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 295.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 7);
    }
    return s;
}
static float f293(float *a, int n)
{
    float s = 293.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 296.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 8);
    }
    return s;
}
static float f294(float *a, int n)
{
    float s = 294.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 297.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 2);
    }
    return s;
}
static float f295(float *a, int n)
{
    float s = 295.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 298.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 3);
    }
    return s;
}
static float f296(float *a, int n)
{
    float s = 296.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 299.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 4);
    }
    return s;
}
static float f297(float *a, int n)
{
    float s = 297.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 300.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 5);
    }
    return s;
}
static float f298(float *a, int n)
{
    float s = 298.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 301.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 6);
    }
    return s;
}
static float f299(float *a, int n)
{
    float s = 299.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 302.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 7);
    }
    return s;
}
static float f300(float *a, int n)
{
    float s = 300.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 303.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 8);
    }
    return s;
}
static float f301(float *a, int n)
{
    float s = 301.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 304.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 2);
    }
    return s;
}
static float f302(float *a, int n)
{
    float s = 302.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 305.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 3);
    }
    return s;
}
static float f303(float *a, int n)
{
    float s = 303.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 306.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 4);
    }
    return s;
}
static float f304(float *a, int n)
{
    float s = 304.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 307.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 5);
    }
    return s;
}
static float f305(float *a, int n)
{
    float s = 305.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 308.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 6);
    }
    return s;
}
static float f306(float *a, int n)
{
    float s = 306.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 309.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 7);
    }
    return s;
}
static float f307(float *a, int n)
{
    float s = 307.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 310.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 8);
    }
    return s;
}
static float f308(float *a, int n)
{
    float s = 308.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 311.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 2);
    }
    return s;
}
static float f309(float *a, int n)
{
    float s = 309.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 312.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 3);
    }
    return s;
}
static float f310(float *a, int n)
{
    float s = 310.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 313.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 4);
    }
    return s;
}
static float f311(float *a, int n)
{
    float s = 311.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 314.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 5);
    }
    return s;
}
static float f312(float *a, int n)
{
    float s = 312.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 315.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 6);
    }
    return s;
}
static float f313(float *a, int n)
{
    float s = 313.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 316.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 7);
    }
    return s;
}
static float f314(float *a, int n)
{
    float s = 314.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 317.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 8);
    }
    return s;
}
static float f315(float *a, int n)
{
    float s = 315.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 318.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 2);
    }
    return s;
}
static float f316(float *a, int n)
{
    float s = 316.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 319.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 3);
    }
    return s;
}
static float f317(float *a, int n)
{
    float s = 317.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 320.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 4);
    }
    return s;
}
static float f318(float *a, int n)
{
    float s = 318.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 321.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 5);
    }
    return s;
}
static float f319(float *a, int n)
{
    float s = 319.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 322.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 6);
    }
    return s;
}
static float f320(float *a, int n)
{
    float s = 320.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 323.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 7);
    }
    return s;
}
static float f321(float *a, int n)
{
    float s = 321.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 324.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 8);
    }
    return s;
}
static float f322(float *a, int n)
{
    float s = 322.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 325.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 2);
    }
    return s;
}
static float f323(float *a, int n)
{
    float s = 323.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 326.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 3);
    }
    return s;
}
static float f324(float *a, int n)
{
    float s = 324.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 327.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 4);
    }
    return s;
}
static float f325(float *a, int n)
{
    float s = 325.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 328.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 5);
    }
    return s;
}
static float f326(float *a, int n)
{
    float s = 326.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 329.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 6);
    }
    return s;
}
static float f327(float *a, int n)
{
    float s = 327.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 330.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 7);
    }
    return s;
}
static float f328(float *a, int n)
{
    float s = 328.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 331.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 8);
    }
    return s;
}
static float f329(float *a, int n)
{
    float s = 329.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 332.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 2);
    }
    return s;
}
static float f330(float *a, int n)
{
    float s = 330.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 333.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 3);
    }
    return s;
}
static float f331(float *a, int n)
{
    float s = 331.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 334.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 4);
    }
    return s;
}
static float f332(float *a, int n)
{
    float s = 332.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 335.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 5);
    }
    return s;
}
static float f333(float *a, int n)
{
    float s = 333.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 336.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 6);
    }
    return s;
}
static float f334(float *a, int n)
{
    float s = 334.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 337.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 7);
    }
    return s;
}
static float f335(float *a, int n)
{
    float s = 335.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 338.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 8);
    }
    return s;
}
static float f336(float *a, int n)
{
    float s = 336.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 339.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 2);
    }
    return s;
}
static float f337(float *a, int n)
{
    float s = 337.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 340.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 3);
    }
    return s;
}
static float f338(float *a, int n)
{
    float s = 338.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 341.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 4);
    }
    return s;
}
static float f339(float *a, int n)
{
    float s = 339.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 342.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 5);
    }
    return s;
}
static float f340(float *a, int n)
{
    float s = 340.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 343.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 6);
    }
    return s;
}
static float f341(float *a, int n)
{
    float s = 341.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 344.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 7);
    }
    return s;
}
static float f342(float *a, int n)
{
    float s = 342.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 345.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 8);
    }
    return s;
}
static float f343(float *a, int n)
{
    float s = 343.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 346.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 2);
    }
    return s;
}
static float f344(float *a, int n)
{
    float s = 344.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 347.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 3);
    }
    return s;
}
static float f345(float *a, int n)
{
    float s = 345.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 348.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 4);
    }
    return s;
}
static float f346(float *a, int n)
{
    float s = 346.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 349.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 5);
    }
    return s;
}
static float f347(float *a, int n)
{
    float s = 347.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 350.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 6);
    }
    return s;
}
static float f348(float *a, int n)
{
    float s = 348.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 351.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 7);
    }
    return s;
}
static float f349(float *a, int n)
{
    float s = 349.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 352.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 8);
    }
    return s;
}
static float f350(float *a, int n)
{
    float s = 350.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 353.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 2);
    }
    return s;
}
static float f351(float *a, int n)
{
    float s = 351.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 354.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 3);
    }
    return s;
}
static float f352(float *a, int n)
{
    float s = 352.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 355.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 4);
    }
    return s;
}
static float f353(float *a, int n)
{
    float s = 353.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 356.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 5);
    }
    return s;
}
static float f354(float *a, int n)
{
    float s = 354.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 357.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 6);
    }
    return s;
}
static float f355(float *a, int n)
{
    float s = 355.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 358.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 7);
    }
    return s;
}
static float f356(float *a, int n)
{
    float s = 356.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 359.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 8);
    }
    return s;
}
static float f357(float *a, int n)
{
    float s = 357.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 360.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 2);
    }
    return s;
}
static float f358(float *a, int n)
{
    float s = 358.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 361.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 3);
    }
    return s;
}
static float f359(float *a, int n)
{
    float s = 359.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 362.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 4);
    }
    return s;
}
static float f360(float *a, int n)
{
    float s = 360.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 363.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 5);
    }
    return s;
}
static float f361(float *a, int n)
{
    float s = 361.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 364.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 6);
    }
    return s;
}
static float f362(float *a, int n)
{
    float s = 362.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 365.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 7);
    }
    return s;
}
static float f363(float *a, int n)
{
    float s = 363.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 366.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 8);
    }
    return s;
}
static float f364(float *a, int n)
{
    float s = 364.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 367.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 2);
    }
    return s;
}
static float f365(float *a, int n)
{
    float s = 365.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 368.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 3);
    }
    return s;
}
static float f366(float *a, int n)
{
    float s = 366.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 369.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 4);
    }
    return s;
}
static float f367(float *a, int n)
{
    float s = 367.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 370.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 5);
    }
    return s;
}
static float f368(float *a, int n)
{
    float s = 368.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 371.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 6);
    }
    return s;
}
static float f369(float *a, int n)
{
    float s = 369.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 372.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 7);
    }
    return s;
}
static float f370(float *a, int n)
{
    float s = 370.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 373.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 8);
    }
    return s;
}
static float f371(float *a, int n)
{
    float s = 371.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 374.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 2);
    }
    return s;
}
static float f372(float *a, int n)
{
    float s = 372.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 375.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 3);
    }
    return s;
}
static float f373(float *a, int n)
{
    float s = 373.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 376.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 4);
    }
    return s;
}
static float f374(float *a, int n)
{
    float s = 374.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 377.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 5);
    }
    return s;
}
static float f375(float *a, int n)
{
    float s = 375.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 378.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 6);
    }
    return s;
}
static float f376(float *a, int n)
{
    float s = 376.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 379.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 7);
    }
    return s;
}
static float f377(float *a, int n)
{
    float s = 377.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 380.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 8);
    }
    return s;
}
static float f378(float *a, int n)
{
    float s = 378.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 381.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 2);
    }
    return s;
}
static float f379(float *a, int n)
{
    float s = 379.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 382.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 3);
    }
    return s;
}
static float f380(float *a, int n)
{
    float s = 380.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 383.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 4);
    }
    return s;
}
static float f381(float *a, int n)
{
    float s = 381.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 384.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 5);
    }
    return s;
}
static float f382(float *a, int n)
{
    float s = 382.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 385.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 6);
    }
    return s;
}
static float f383(float *a, int n)
{
    float s = 383.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 386.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 7);
    }
    return s;
}
static float f384(float *a, int n)
{
    float s = 384.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 387.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 8);
    }
    return s;
}
static float f385(float *a, int n)
{
    float s = 385.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 388.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 2);
    }
    return s;
}
static float f386(float *a, int n)
{
    float s = 386.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 389.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 3);
    }
    return s;
}
static float f387(float *a, int n)
{
    float s = 387.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 390.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 4);
    }
    return s;
}
static float f388(float *a, int n)
{
    float s = 388.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 391.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 5);
    }
    return s;
}
static float f389(float *a, int n)
{
    float s = 389.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 392.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 6);
    }
    return s;
}
static float f390(float *a, int n)
{
    float s = 390.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 393.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 7);
    }
    return s;
}
static float f391(float *a, int n)
{
    float s = 391.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 394.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 8);
    }
    return s;
}
static float f392(float *a, int n)
{
    float s = 392.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 395.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 2);
    }
    return s;
}
static float f393(float *a, int n)
{
    float s = 393.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 396.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 3);
    }
    return s;
}
static float f394(float *a, int n)
{
    float s = 394.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 397.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 4);
    }
    return s;
}
static float f395(float *a, int n)
{
    float s = 395.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 398.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 5);
    }
    return s;
}
static float f396(float *a, int n)
{
    float s = 396.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 399.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 6);
    }
    return s;
}
static float f397(float *a, int n)
{
    float s = 397.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 400.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 7);
    }
    return s;
}
static float f398(float *a, int n)
{
    float s = 398.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 401.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 8);
    }
    return s;
}
static float f399(float *a, int n)
{
    float s = 399.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 402.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 2);
    }
    return s;
}
static float f400(float *a, int n)
{
    float s = 400.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 403.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 3);
    }
    return s;
}
static float f401(float *a, int n)
{
    float s = 401.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 404.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 4);
    }
    return s;
}
static float f402(float *a, int n)
{
    float s = 402.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 405.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 5);
    }
    return s;
}
static float f403(float *a, int n)
{
    float s = 403.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 406.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 6);
    }
    return s;
}
static float f404(float *a, int n)
{
    float s = 404.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 407.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 7);
    }
    return s;
}
static float f405(float *a, int n)
{
    float s = 405.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 408.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 8);
    }
    return s;
}
static float f406(float *a, int n)
{
    float s = 406.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 409.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 2);
    }
    return s;
}
static float f407(float *a, int n)
{
    float s = 407.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 410.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 3);
    }
    return s;
}
static float f408(float *a, int n)
{
    float s = 408.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 411.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 4);
    }
    return s;
}
static float f409(float *a, int n)
{
    float s = 409.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 412.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 5);
    }
    return s;
}
static float f410(float *a, int n)
{
    float s = 410.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 413.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 6);
    }
    return s;
}
static float f411(float *a, int n)
{
    float s = 411.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 414.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 7);
    }
    return s;
}
static float f412(float *a, int n)
{
    float s = 412.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 415.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 8);
    }
    return s;
}
static float f413(float *a, int n)
{
    float s = 413.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 416.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 2);
    }
    return s;
}
static float f414(float *a, int n)
{
    float s = 414.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 417.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 3);
    }
    return s;
}
static float f415(float *a, int n)
{
    float s = 415.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 418.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 4);
    }
    return s;
}
static float f416(float *a, int n)
{
    float s = 416.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 419.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 5);
    }
    return s;
}
static float f417(float *a, int n)
{
    float s = 417.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 420.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 6);
    }
    return s;
}
static float f418(float *a, int n)
{
    float s = 418.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 421.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 7);
    }
    return s;
}
static float f419(float *a, int n)
{
    float s = 419.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 422.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 8);
    }
    return s;
}
static float f420(float *a, int n)
{
    float s = 420.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 423.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 2);
    }
    return s;
}
static float f421(float *a, int n)
{
    float s = 421.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 424.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 3);
    }
    return s;
}
static float f422(float *a, int n)
{
    float s = 422.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 425.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 4);
    }
    return s;
}
static float f423(float *a, int n)
{
    float s = 423.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 426.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 5);
    }
    return s;
}
static float f424(float *a, int n)
{
    float s = 424.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 427.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 6);
    }
    return s;
}
static float f425(float *a, int n)
{
    float s = 425.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 428.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 7);
    }
    return s;
}
static float f426(float *a, int n)
{
    float s = 426.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 429.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 8);
    }
    return s;
}
static float f427(float *a, int n)
{
    float s = 427.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 430.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 2);
    }
    return s;
}
static float f428(float *a, int n)
{
    float s = 428.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 431.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 3);
    }
    return s;
}
static float f429(float *a, int n)
{
    float s = 429.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 432.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 4);
    }
    return s;
}
static float f430(float *a, int n)
{
    float s = 430.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 433.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 5);
    }
    return s;
}
static float f431(float *a, int n)
{
    float s = 431.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 434.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 6);
    }
    return s;
}
static float f432(float *a, int n)
{
    float s = 432.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 435.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 7);
    }
    return s;
}
static float f433(float *a, int n)
{
    float s = 433.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 436.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 8);
    }
    return s;
}
static float f434(float *a, int n)
{
    float s = 434.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 437.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 2);
    }
    return s;
}
static float f435(float *a, int n)
{
    float s = 435.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 438.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 3);
    }
    return s;
}
static float f436(float *a, int n)
{
    float s = 436.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 439.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 4);
    }
    return s;
}
static float f437(float *a, int n)
{
    float s = 437.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 440.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 5);
    }
    return s;
}
static float f438(float *a, int n)
{
    float s = 438.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 441.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 6);
    }
    return s;
}
static float f439(float *a, int n)
{
    float s = 439.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 442.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 7);
    }
    return s;
}
static float f440(float *a, int n)
{
    float s = 440.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 443.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 8);
    }
    return s;
}
static float f441(float *a, int n)
{
    float s = 441.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 444.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 2);
    }
    return s;
}
static float f442(float *a, int n)
{
    float s = 442.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 445.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 3);
    }
    return s;
}
static float f443(float *a, int n)
{
    float s = 443.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 446.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 4);
    }
    return s;
}
static float f444(float *a, int n)
{
    float s = 444.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 447.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 5);
    }
    return s;
}
static float f445(float *a, int n)
{
    float s = 445.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 448.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 6);
    }
    return s;
}
static float f446(float *a, int n)
{
    float s = 446.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 449.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 7);
    }
    return s;
}
static float f447(float *a, int n)
{
    float s = 447.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 450.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 8);
    }
    return s;
}
static float f448(float *a, int n)
{
    float s = 448.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 451.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 2);
    }
    return s;
}
static float f449(float *a, int n)
{
    float s = 449.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 452.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 3);
    }
    return s;
}
static float f450(float *a, int n)
{
    float s = 450.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 453.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 4);
    }
    return s;
}
static float f451(float *a, int n)
{
    float s = 451.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 454.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 5);
    }
    return s;
}
static float f452(float *a, int n)
{
    float s = 452.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 455.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 6);
    }
    return s;
}
static float f453(float *a, int n)
{
    float s = 453.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 456.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 7);
    }
    return s;
}
static float f454(float *a, int n)
{
    float s = 454.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 457.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 8);
    }
    return s;
}
static float f455(float *a, int n)
{
    float s = 455.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 458.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 2);
    }
    return s;
}
static float f456(float *a, int n)
{
    float s = 456.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 459.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 3);
    }
    return s;
}
static float f457(float *a, int n)
{
    float s = 457.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 460.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 4);
    }
    return s;
}
static float f458(float *a, int n)
{
    float s = 458.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 461.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 5);
    }
    return s;
}
static float f459(float *a, int n)
{
    float s = 459.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 462.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 6);
    }
    return s;
}
static float f460(float *a, int n)
{
    float s = 460.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 463.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 7);
    }
    return s;
}
static float f461(float *a, int n)
{
    float s = 461.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 464.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 8);
    }
    return s;
}
static float f462(float *a, int n)
{
    float s = 462.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 465.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 2);
    }
    return s;
}
static float f463(float *a, int n)
{
    float s = 463.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 466.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 3);
    }
    return s;
}
static float f464(float *a, int n)
{
    float s = 464.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 467.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 4);
    }
    return s;
}
static float f465(float *a, int n)
{
    float s = 465.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 468.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 5);
    }
    return s;
}
static float f466(float *a, int n)
{
    float s = 466.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 469.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 6);
    }
    return s;
}
static float f467(float *a, int n)
{
    float s = 467.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 470.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 7);
    }
    return s;
}
static float f468(float *a, int n)
{
    float s = 468.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 471.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 8);
    }
    return s;
}
static float f469(float *a, int n)
{
    float s = 469.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 472.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 2);
    }
    return s;
}
static float f470(float *a, int n)
{
    float s = 470.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 473.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 3);
    }
    return s;
}
static float f471(float *a, int n)
{
    float s = 471.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 474.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 4);
    }
    return s;
}
static float f472(float *a, int n)
{
    float s = 472.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 475.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 5);
    }
    return s;
}
static float f473(float *a, int n)
{
    float s = 473.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 476.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 6);
    }
    return s;
}
static float f474(float *a, int n)
{
    float s = 474.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 477.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 7);
    }
    return s;
}
static float f475(float *a, int n)
{
    float s = 475.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 478.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 8);
    }
    return s;
}
static float f476(float *a, int n)
{
    float s = 476.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 479.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 2);
    }
    return s;
}
static float f477(float *a, int n)
{
    float s = 477.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 480.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 3);
    }
    return s;
}
static float f478(float *a, int n)
{
    float s = 478.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 481.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 4);
    }
    return s;
}
static float f479(float *a, int n)
{
    float s = 479.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 482.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 5);
    }
    return s;
}
static float f480(float *a, int n)
{
    float s = 480.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 483.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 6);
    }
    return s;
}
static float f481(float *a, int n)
{
    float s = 481.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 484.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 7);
    }
    return s;
}
static float f482(float *a, int n)
{
    float s = 482.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 485.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 8);
    }
    return s;
}
static float f483(float *a, int n)
{
    float s = 483.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 486.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 2);
    }
    return s;
}
static float f484(float *a, int n)
{
    float s = 484.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 487.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 3);
    }
    return s;
}
static float f485(float *a, int n)
{
    float s = 485.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 488.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 4);
    }
    return s;
}
static float f486(float *a, int n)
{
    float s = 486.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 489.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 5);
    }
    return s;
}
static float f487(float *a, int n)
{
    float s = 487.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 490.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 6);
    }
    return s;
}
static float f488(float *a, int n)
{
    float s = 488.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 491.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 7);
    }
    return s;
}
static float f489(float *a, int n)
{
    float s = 489.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 492.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 8);
    }
    return s;
}
static float f490(float *a, int n)
{
    float s = 490.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 493.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 2);
    }
    return s;
}
static float f491(float *a, int n)
{
    float s = 491.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 494.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 3);
    }
    return s;
}
static float f492(float *a, int n)
{
    float s = 492.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 495.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 4);
    }
    return s;
}
static float f493(float *a, int n)
{
    float s = 493.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 496.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 5);
    }
    return s;
}
static float f494(float *a, int n)
{
    float s = 494.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 497.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 6);
    }
    return s;
}
static float f495(float *a, int n)
{
    float s = 495.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 498.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 7);
    }
    return s;
}
static float f496(float *a, int n)
{
    float s = 496.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 499.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 8);
    }
    return s;
}
static float f497(float *a, int n)
{
    float s = 497.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 500.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 2);
    }
    return s;
}
static float f498(float *a, int n)
{
    float s = 498.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 501.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 3);
    }
    return s;
}
static float f499(float *a, int n)
{
    float s = 499.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 502.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 4);
    }
    return s;
}
static float f500(float *a, int n)
{
    float s = 500.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 503.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 5);
    }
    return s;
}
static float f501(float *a, int n)
{
    float s = 501.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 504.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 6);
    }
    return s;
}
static float f502(float *a, int n)
{
    float s = 502.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 505.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 7);
    }
    return s;
}
static float f503(float *a, int n)
{
    float s = 503.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 506.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 8);
    }
    return s;
}
static float f504(float *a, int n)
{
    float s = 504.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 507.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 2);
    }
    return s;
}
static float f505(float *a, int n)
{
    float s = 505.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 508.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 3);
    }
    return s;
}
static float f506(float *a, int n)
{
    float s = 506.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 509.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 4);
    }
    return s;
}
static float f507(float *a, int n)
{
    float s = 507.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 510.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 5);
    }
    return s;
}
static float f508(float *a, int n)
{
    float s = 508.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 511.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 6);
    }
    return s;
}
static float f509(float *a, int n)
{
    float s = 509.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 512.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 7);
    }
    return s;
}
static float f510(float *a, int n)
{
    float s = 510.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 513.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 8);
    }
    return s;
}
static float f511(float *a, int n)
{
    float s = 511.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 514.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 2);
    }
    return s;
}
static float f512(float *a, int n)
{
    float s = 512.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 515.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 3);
    }
    return s;
}
static float f513(float *a, int n)
{
    float s = 513.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 516.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 4);
    }
    return s;
}
static float f514(float *a, int n)
{
    float s = 514.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 517.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 5);
    }
    return s;
}
static float f515(float *a, int n)
{
    float s = 515.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 518.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 6);
    }
    return s;
}
static float f516(float *a, int n)
{
    float s = 516.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 519.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 7);
    }
    return s;
}
static float f517(float *a, int n)
{
    float s = 517.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 520.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 8);
    }
    return s;
}
static float f518(float *a, int n)
{
    float s = 518.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 521.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 2);
    }
    return s;
}
static float f519(float *a, int n)
{
    float s = 519.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 522.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 3);
    }
    return s;
}
static float f520(float *a, int n)
{
    float s = 520.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 523.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 4);
    }
    return s;
}
static float f521(float *a, int n)
{
    float s = 521.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 524.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 5);
    }
    return s;
}
static float f522(float *a, int n)
{
    float s = 522.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 525.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 6);
    }
    return s;
}
static float f523(float *a, int n)
{
    float s = 523.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 526.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 7);
    }
    return s;
}
static float f524(float *a, int n)
{
    float s = 524.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 527.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 8);
    }
    return s;
}
static float f525(float *a, int n)
{
    float s = 525.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 528.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 2);
    }
    return s;
}
static float f526(float *a, int n)
{
    float s = 526.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 529.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 3);
    }
    return s;
}
static float f527(float *a, int n)
{
    float s = 527.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 530.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 4);
    }
    return s;
}
static float f528(float *a, int n)
{
    float s = 528.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 531.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 5);
    }
    return s;
}
static float f529(float *a, int n)
{
    float s = 529.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 532.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 6);
    }
    return s;
}
static float f530(float *a, int n)
{
    float s = 530.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 533.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 7);
    }
    return s;
}
static float f531(float *a, int n)
{
    float s = 531.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 534.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 8);
    }
    return s;
}
static float f532(float *a, int n)
{
    float s = 532.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 535.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 2);
    }
    return s;
}
static float f533(float *a, int n)
{
    float s = 533.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 536.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 3);
    }
    return s;
}
static float f534(float *a, int n)
{
    float s = 534.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 537.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 4);
    }
    return s;
}
static float f535(float *a, int n)
{
    float s = 535.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 538.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 5);
    }
    return s;
}
static float f536(float *a, int n)
{
    float s = 536.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 539.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 6);
    }
    return s;
}
static float f537(float *a, int n)
{
    float s = 537.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 540.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 7);
    }
    return s;
}
static float f538(float *a, int n)
{
    float s = 538.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 541.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 8);
    }
    return s;
}
static float f539(float *a, int n)
{
    float s = 539.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 542.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 2);
    }
    return s;
}
static float f540(float *a, int n)
{
    float s = 540.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 543.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 3);
    }
    return s;
}
static float f541(float *a, int n)
{
    float s = 541.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 544.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 4);
    }
    return s;
}
static float f542(float *a, int n)
{
    float s = 542.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 545.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 5);
    }
    return s;
}
static float f543(float *a, int n)
{
    float s = 543.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 546.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 6);
    }
    return s;
}
static float f544(float *a, int n)
{
    float s = 544.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 547.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 7);
    }
    return s;
}
static float f545(float *a, int n)
{
    float s = 545.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 548.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 8);
    }
    return s;
}
static float f546(float *a, int n)
{
    float s = 546.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 549.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 2);
    }
    return s;
}
static float f547(float *a, int n)
{
    float s = 547.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 550.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 3);
    }
    return s;
}
static float f548(float *a, int n)
{
    float s = 548.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 551.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 4);
    }
    return s;
}
static float f549(float *a, int n)
{
    float s = 549.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 552.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 5);
    }
    return s;
}
static float f550(float *a, int n)
{
    float s = 550.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 553.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 6);
    }
    return s;
}
static float f551(float *a, int n)
{
    float s = 551.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 554.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 7);
    }
    return s;
}
static float f552(float *a, int n)
{
    float s = 552.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 555.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 8);
    }
    return s;
}
static float f553(float *a, int n)
{
    float s = 553.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 556.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 2);
    }
    return s;
}
static float f554(float *a, int n)
{
    float s = 554.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 557.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 3);
    }
    return s;
}
static float f555(float *a, int n)
{
    float s = 555.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 558.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 4);
    }
    return s;
}
static float f556(float *a, int n)
{
    float s = 556.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 559.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 5);
    }
    return s;
}
static float f557(float *a, int n)
{
    float s = 557.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 560.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 6);
    }
    return s;
}
static float f558(float *a, int n)
{
    float s = 558.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 561.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 7);
    }
    return s;
}
static float f559(float *a, int n)
{
    float s = 559.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 562.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 8);
    }
    return s;
}
static float f560(float *a, int n)
{
    float s = 560.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 563.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 2);
    }
    return s;
}
static float f561(float *a, int n)
{
    float s = 561.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 564.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 3);
    }
    return s;
}
static float f562(float *a, int n)
{
    float s = 562.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 565.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 4);
    }
    return s;
}
static float f563(float *a, int n)
{
    float s = 563.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 566.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 5);
    }
    return s;
}
static float f564(float *a, int n)
{
    float s = 564.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 567.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 6);
    }
    return s;
}
static float f565(float *a, int n)
{
    float s = 565.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 568.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 7);
    }
    return s;
}
static float f566(float *a, int n)
{
    float s = 566.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 569.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 8);
    }
    return s;
}
static float f567(float *a, int n)
{
    float s = 567.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 570.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 2);
    }
    return s;
}
static float f568(float *a, int n)
{
    float s = 568.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 571.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 3);
    }
    return s;
}
static float f569(float *a, int n)
{
    float s = 569.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 572.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 4);
    }
    return s;
}
static float f570(float *a, int n)
{
    float s = 570.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 573.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 5);
    }
    return s;
}
static float f571(float *a, int n)
{
    float s = 571.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 574.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 6);
    }
    return s;
}
static float f572(float *a, int n)
{
    float s = 572.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 575.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 7);
    }
    return s;
}
static float f573(float *a, int n)
{
    float s = 573.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 576.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 8);
    }
    return s;
}
static float f574(float *a, int n)
{
    float s = 574.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 577.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 2);
    }
    return s;
}
static float f575(float *a, int n)
{
    float s = 575.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 578.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 3);
    }
    return s;
}
static float f576(float *a, int n)
{
    float s = 576.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 579.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 4);
    }
    return s;
}
static float f577(float *a, int n)
{
    float s = 577.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 580.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 5);
    }
    return s;
}
static float f578(float *a, int n)
{
    float s = 578.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 581.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 6);
    }
    return s;
}
static float f579(float *a, int n)
{
    float s = 579.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 582.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 7);
    }
    return s;
}
static float f580(float *a, int n)
{
    float s = 580.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 583.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 8);
    }
    return s;
}
static float f581(float *a, int n)
{
    float s = 581.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 584.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 2);
    }
    return s;
}
static float f582(float *a, int n)
{
    float s = 582.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 585.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 3);
    }
    return s;
}
static float f583(float *a, int n)
{
    float s = 583.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 586.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 4);
    }
    return s;
}
static float f584(float *a, int n)
{
    float s = 584.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 587.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 5);
    }
    return s;
}
static float f585(float *a, int n)
{
    float s = 585.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 588.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 6);
    }
    return s;
}
static float f586(float *a, int n)
{
    float s = 586.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 589.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 7);
    }
    return s;
}
static float f587(float *a, int n)
{
    float s = 587.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 590.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 8);
    }
    return s;
}
static float f588(float *a, int n)
{
    float s = 588.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 591.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 2);
    }
    return s;
}
static float f589(float *a, int n)
{
    float s = 589.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 592.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 3);
    }
    return s;
}
static float f590(float *a, int n)
{
    float s = 590.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 593.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 4);
    }
    return s;
}
static float f591(float *a, int n)
{
    float s = 591.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 594.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 5);
    }
    return s;
}
static float f592(float *a, int n)
{
    float s = 592.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 595.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 6);
    }
    return s;
}
static float f593(float *a, int n)
{
    float s = 593.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 596.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 7);
    }
    return s;
}
static float f594(float *a, int n)
{
    float s = 594.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 597.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 8);
    }
    return s;
}
static float f595(float *a, int n)
{
    float s = 595.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 598.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 2);
    }
    return s;
}
static float f596(float *a, int n)
{
    float s = 596.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 599.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 3);
    }
    return s;
}
static float f597(float *a, int n)
{
    float s = 597.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 600.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 4);
    }
    return s;
}
static float f598(float *a, int n)
{
    float s = 598.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 601.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 5);
    }
    return s;
}
static float f599(float *a, int n)
{
    float s = 599.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 602.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 6);
    }
    return s;
}
static float f600(float *a, int n)
{
    float s = 600.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 603.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 7);
    }
    return s;
}
static float f601(float *a, int n)
{
    float s = 601.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 604.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 8);
    }
    return s;
}
static float f602(float *a, int n)
{
    float s = 602.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 605.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 2);
    }
    return s;
}
static float f603(float *a, int n)
{
    float s = 603.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 606.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 3);
    }
    return s;
}
static float f604(float *a, int n)
{
    float s = 604.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 607.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 4);
    }
    return s;
}
static float f605(float *a, int n)
{
    float s = 605.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 608.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 5);
    }
    return s;
}
static float f606(float *a, int n)
{
    float s = 606.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 609.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 6);
    }
    return s;
}
static float f607(float *a, int n)
{
    float s = 607.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 610.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 7);
    }
    return s;
}
static float f608(float *a, int n)
{
    float s = 608.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 611.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 8);
    }
    return s;
}
static float f609(float *a, int n)
{
    float s = 609.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 612.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 2);
    }
    return s;
}
static float f610(float *a, int n)
{
    float s = 610.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 613.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 3);
    }
    return s;
}
static float f611(float *a, int n)
{
    float s = 611.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 614.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 4);
    }
    return s;
}
static float f612(float *a, int n)
{
    float s = 612.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 615.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 5);
    }
    return s;
}
static float f613(float *a, int n)
{
    float s = 613.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 616.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 6);
    }
    return s;
}
static float f614(float *a, int n)
{
    float s = 614.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 617.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 7);
    }
    return s;
}
static float f615(float *a, int n)
{
    float s = 615.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 618.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 8);
    }
    return s;
}
static float f616(float *a, int n)
{
    float s = 616.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 619.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 2);
    }
    return s;
}
static float f617(float *a, int n)
{
    float s = 617.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 620.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 3);
    }
    return s;
}
static float f618(float *a, int n)
{
    float s = 618.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 621.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 4);
    }
    return s;
}
static float f619(float *a, int n)
{
    float s = 619.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 622.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 5);
    }
    return s;
}
static float f620(float *a, int n)
{
    float s = 620.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 623.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 6);
    }
    return s;
}
static float f621(float *a, int n)
{
    float s = 621.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 624.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 7);
    }
    return s;
}
static float f622(float *a, int n)
{
    float s = 622.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 625.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 8);
    }
    return s;
}
static float f623(float *a, int n)
{
    float s = 623.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 626.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 2);
    }
    return s;
}
static float f624(float *a, int n)
{
    float s = 624.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 627.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 3);
    }
    return s;
}
static float f625(float *a, int n)
{
    float s = 625.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 628.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 4);
    }
    return s;
}
static float f626(float *a, int n)
{
    float s = 626.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 629.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 5);
    }
    return s;
}
static float f627(float *a, int n)
{
    float s = 627.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 630.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 6);
    }
    return s;
}
static float f628(float *a, int n)
{
    float s = 628.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 631.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 7);
    }
    return s;
}
static float f629(float *a, int n)
{
    float s = 629.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 632.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 8);
    }
    return s;
}
static float f630(float *a, int n)
{
    float s = 630.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 633.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 2);
    }
    return s;
}
static float f631(float *a, int n)
{
    float s = 631.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 634.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 3);
    }
    return s;
}
static float f632(float *a, int n)
{
    float s = 632.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 635.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 4);
    }
    return s;
}
static float f633(float *a, int n)
{
    float s = 633.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 636.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 5);
    }
    return s;
}
static float f634(float *a, int n)
{
    float s = 634.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 637.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 6);
    }
    return s;
}
static float f635(float *a, int n)
{
    float s = 635.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 638.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 7);
    }
    return s;
}
static float f636(float *a, int n)
{
    float s = 636.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 639.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 8);
    }
    return s;
}
static float f637(float *a, int n)
{
    float s = 637.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 640.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 2);
    }
    return s;
}
static float f638(float *a, int n)
{
    float s = 638.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 641.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 3);
    }
    return s;
}
static float f639(float *a, int n)
{
    float s = 639.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 642.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 4);
    }
    return s;
}
static float f640(float *a, int n)
{
    float s = 640.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 643.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 5);
    }
    return s;
}
static float f641(float *a, int n)
{
    float s = 641.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 644.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 6);
    }
    return s;
}
static float f642(float *a, int n)
{
    float s = 642.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 645.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 7);
    }
    return s;
}
static float f643(float *a, int n)
{
    float s = 643.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 646.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 8);
    }
    return s;
}
static float f644(float *a, int n)
{
    float s = 644.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 647.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 2);
    }
    return s;
}
static float f645(float *a, int n)
{
    float s = 645.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 648.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 3);
    }
    return s;
}
static float f646(float *a, int n)
{
    float s = 646.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 649.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 4);
    }
    return s;
}
static float f647(float *a, int n)
{
    float s = 647.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 650.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 5);
    }
    return s;
}
static float f648(float *a, int n)
{
    float s = 648.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 651.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 6);
    }
    return s;
}
static float f649(float *a, int n)
{
    float s = 649.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 652.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 7);
    }
    return s;
}
static float f650(float *a, int n)
{
    float s = 650.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 653.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 8);
    }
    return s;
}
static float f651(float *a, int n)
{
    float s = 651.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 654.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 2);
    }
    return s;
}
static float f652(float *a, int n)
{
    float s = 652.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 655.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 3);
    }
    return s;
}
static float f653(float *a, int n)
{
    float s = 653.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 656.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 4);
    }
    return s;
}
static float f654(float *a, int n)
{
    float s = 654.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 657.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 5);
    }
    return s;
}
static float f655(float *a, int n)
{
    float s = 655.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 658.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 6);
    }
    return s;
}
static float f656(float *a, int n)
{
    float s = 656.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 659.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 7);
    }
    return s;
}
static float f657(float *a, int n)
{
    float s = 657.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 660.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 8);
    }
    return s;
}
static float f658(float *a, int n)
{
    float s = 658.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 661.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 2);
    }
    return s;
}
static float f659(float *a, int n)
{
    float s = 659.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 662.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 3);
    }
    return s;
}
static float f660(float *a, int n)
{
    float s = 660.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 663.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 4);
    }
    return s;
}
static float f661(float *a, int n)
{
    float s = 661.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 664.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 5);
    }
    return s;
}
static float f662(float *a, int n)
{
    float s = 662.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 665.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 6);
    }
    return s;
}
static float f663(float *a, int n)
{
    float s = 663.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 666.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 7);
    }
    return s;
}
static float f664(float *a, int n)
{
    float s = 664.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 667.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 8);
    }
    return s;
}
static float f665(float *a, int n)
{
    float s = 665.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 668.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 2);
    }
    return s;
}
static float f666(float *a, int n)
{
    float s = 666.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 669.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 3);
    }
    return s;
}
static float f667(float *a, int n)
{
    float s = 667.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 670.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 4);
    }
    return s;
}
static float f668(float *a, int n)
{
    float s = 668.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 671.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 5);
    }
    return s;
}
static float f669(float *a, int n)
{
    float s = 669.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 672.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 6);
    }
    return s;
}
static float f670(float *a, int n)
{
    float s = 670.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 673.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 7);
    }
    return s;
}
static float f671(float *a, int n)
{
    float s = 671.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 674.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 8);
    }
    return s;
}
static float f672(float *a, int n)
{
    float s = 672.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 675.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 2);
    }
    return s;
}
static float f673(float *a, int n)
{
    float s = 673.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 676.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 3);
    }
    return s;
}
static float f674(float *a, int n)
{
    float s = 674.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 677.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 4);
    }
    return s;
}
static float f675(float *a, int n)
{
    float s = 675.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 678.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 5);
    }
    return s;
}
static float f676(float *a, int n)
{
    float s = 676.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 679.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 6);
    }
    return s;
}
static float f677(float *a, int n)
{
    float s = 677.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 680.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 7);
    }
    return s;
}
static float f678(float *a, int n)
{
    float s = 678.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 681.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 8);
    }
    return s;
}
static float f679(float *a, int n)
{
    float s = 679.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 682.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 2);
    }
    return s;
}
static float f680(float *a, int n)
{
    float s = 680.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 683.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 3);
    }
    return s;
}
static float f681(float *a, int n)
{
    float s = 681.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 684.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 4);
    }
    return s;
}
static float f682(float *a, int n)
{
    float s = 682.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 685.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 5);
    }
    return s;
}
static float f683(float *a, int n)
{
    float s = 683.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 686.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 6);
    }
    return s;
}
static float f684(float *a, int n)
{
    float s = 684.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 687.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 7);
    }
    return s;
}
static float f685(float *a, int n)
{
    float s = 685.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 688.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 8);
    }
    return s;
}
static float f686(float *a, int n)
{
    float s = 686.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 689.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 2);
    }
    return s;
}
static float f687(float *a, int n)
{
    float s = 687.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 690.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 3);
    }
    return s;
}
static float f688(float *a, int n)
{
    float s = 688.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 691.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 4);
    }
    return s;
}
static float f689(float *a, int n)
{
    float s = 689.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 692.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 5);
    }
    return s;
}
static float f690(float *a, int n)
{
    float s = 690.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 693.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 6);
    }
    return s;
}
static float f691(float *a, int n)
{
    float s = 691.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 694.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 7);
    }
    return s;
}
static float f692(float *a, int n)
{
    float s = 692.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 695.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 8);
    }
    return s;
}
static float f693(float *a, int n)
{
    float s = 693.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 696.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 2);
    }
    return s;
}
static float f694(float *a, int n)
{
    float s = 694.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 697.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 3);
    }
    return s;
}
static float f695(float *a, int n)
{
    float s = 695.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 698.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 4);
    }
    return s;
}
static float f696(float *a, int n)
{
    float s = 696.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 699.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 5);
    }
    return s;
}
static float f697(float *a, int n)
{
    float s = 697.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 700.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 6);
    }
    return s;
}
static float f698(float *a, int n)
{
    float s = 698.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 701.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 7);
    }
    return s;
}
static float f699(float *a, int n)
{
    float s = 699.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 702.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 8);
    }
    return s;
}
static float f700(float *a, int n)
{
    float s = 700.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 703.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 2);
    }
    return s;
}
static float f701(float *a, int n)
{
    float s = 701.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 704.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 3);
    }
    return s;
}
static float f702(float *a, int n)
{
    float s = 702.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 705.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 4);
    }
    return s;
}
static float f703(float *a, int n)
{
    float s = 703.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 706.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 5);
    }
    return s;
}
static float f704(float *a, int n)
{
    float s = 704.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 707.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 6);
    }
    return s;
}
static float f705(float *a, int n)
{
    float s = 705.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 708.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 7);
    }
    return s;
}
static float f706(float *a, int n)
{
    float s = 706.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 709.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 8);
    }
    return s;
}
static float f707(float *a, int n)
{
    float s = 707.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 710.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 2);
    }
    return s;
}
static float f708(float *a, int n)
{
    float s = 708.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 711.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 3);
    }
    return s;
}
static float f709(float *a, int n)
{
    float s = 709.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 712.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 4);
    }
    return s;
}
static float f710(float *a, int n)
{
    float s = 710.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 713.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 5);
    }
    return s;
}
static float f711(float *a, int n)
{
    float s = 711.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 714.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 6);
    }
    return s;
}
static float f712(float *a, int n)
{
    float s = 712.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 715.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 7);
    }
    return s;
}
static float f713(float *a, int n)
{
    float s = 713.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 716.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 8);
    }
    return s;
}
static float f714(float *a, int n)
{
    float s = 714.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 717.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 2);
    }
    return s;
}
static float f715(float *a, int n)
{
    float s = 715.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 718.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 3);
    }
    return s;
}
static float f716(float *a, int n)
{
    float s = 716.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 719.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 4);
    }
    return s;
}
static float f717(float *a, int n)
{
    float s = 717.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 720.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 5);
    }
    return s;
}
static float f718(float *a, int n)
{
    float s = 718.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 721.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 6);
    }
    return s;
}
static float f719(float *a, int n)
{
    float s = 719.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 722.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 7);
    }
    return s;
}
static float f720(float *a, int n)
{
    float s = 720.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 723.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 8);
    }
    return s;
}
static float f721(float *a, int n)
{
    float s = 721.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 724.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 2);
    }
    return s;
}
static float f722(float *a, int n)
{
    float s = 722.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 725.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 3);
    }
    return s;
}
static float f723(float *a, int n)
{
    float s = 723.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 726.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 4);
    }
    return s;
}
static float f724(float *a, int n)
{
    float s = 724.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 727.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 5);
    }
    return s;
}
static float f725(float *a, int n)
{
    float s = 725.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 728.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 6);
    }
    return s;
}
static float f726(float *a, int n)
{
    float s = 726.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 729.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 7);
    }
    return s;
}
static float f727(float *a, int n)
{
    float s = 727.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 730.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 8);
    }
    return s;
}
static float f728(float *a, int n)
{
    float s = 728.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 731.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 2);
    }
    return s;
}
static float f729(float *a, int n)
{
    float s = 729.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 732.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 3);
    }
    return s;
}
static float f730(float *a, int n)
{
    float s = 730.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 733.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 4);
    }
    return s;
}
static float f731(float *a, int n)
{
    float s = 731.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 734.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 5);
    }
    return s;
}
static float f732(float *a, int n)
{
    float s = 732.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 735.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 6);
    }
    return s;
}
static float f733(float *a, int n)
{
    float s = 733.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 736.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 7);
    }
    return s;
}
static float f734(float *a, int n)
{
    float s = 734.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 737.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 8);
    }
    return s;
}
static float f735(float *a, int n)
{
    float s = 735.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 738.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 2);
    }
    return s;
}
static float f736(float *a, int n)
{
    float s = 736.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 739.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 3);
    }
    return s;
}
static float f737(float *a, int n)
{
    float s = 737.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 740.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 4);
    }
    return s;
}
static float f738(float *a, int n)
{
    float s = 738.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 741.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 5);
    }
    return s;
}
static float f739(float *a, int n)
{
    float s = 739.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 742.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 6);
    }
    return s;
}
static float f740(float *a, int n)
{
    float s = 740.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 743.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 7);
    }
    return s;
}
static float f741(float *a, int n)
{
    float s = 741.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 744.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 8);
    }
    return s;
}
static float f742(float *a, int n)
{
    float s = 742.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 745.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 2);
    }
    return s;
}
static float f743(float *a, int n)
{
    float s = 743.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 746.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 3);
    }
    return s;
}
static float f744(float *a, int n)
{
    float s = 744.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 747.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 4);
    }
    return s;
}
static float f745(float *a, int n)
{
    float s = 745.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 748.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 5);
    }
    return s;
}
static float f746(float *a, int n)
{
    float s = 746.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 749.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 6);
    }
    return s;
}
static float f747(float *a, int n)
{
    float s = 747.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 750.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 7);
    }
    return s;
}
static float f748(float *a, int n)
{
    float s = 748.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 751.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 8);
    }
    return s;
}
static float f749(float *a, int n)
{
    float s = 749.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 752.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 2);
    }
    return s;
}
static float f750(float *a, int n)
{
    float s = 750.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 753.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 3);
    }
    return s;
}
static float f751(float *a, int n)
{
    float s = 751.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 754.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 4);
    }
    return s;
}
static float f752(float *a, int n)
{
    float s = 752.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 755.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 5);
    }
    return s;
}
static float f753(float *a, int n)
{
    float s = 753.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 756.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 6);
    }
    return s;
}
static float f754(float *a, int n)
{
    float s = 754.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 757.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 7);
    }
    return s;
}
static float f755(float *a, int n)
{
    float s = 755.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 758.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 8);
    }
    return s;
}
static float f756(float *a, int n)
{
    float s = 756.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 759.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 2);
    }
    return s;
}
static float f757(float *a, int n)
{
    float s = 757.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 760.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 3);
    }
    return s;
}
static float f758(float *a, int n)
{
    float s = 758.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 761.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 4);
    }
    return s;
}
static float f759(float *a, int n)
{
    float s = 759.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 762.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 5);
    }
    return s;
}
static float f760(float *a, int n)
{
    float s = 760.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 763.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 6);
    }
    return s;
}
static float f761(float *a, int n)
{
    float s = 761.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 764.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 7);
    }
    return s;
}
static float f762(float *a, int n)
{
    float s = 762.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 765.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 8);
    }
    return s;
}
static float f763(float *a, int n)
{
    float s = 763.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 766.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 2);
    }
    return s;
}
static float f764(float *a, int n)
{
    float s = 764.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 767.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 3);
    }
    return s;
}
static float f765(float *a, int n)
{
    float s = 765.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 768.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 4);
    }
    return s;
}
static float f766(float *a, int n)
{
    float s = 766.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 769.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 5);
    }
    return s;
}
static float f767(float *a, int n)
{
    float s = 767.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 770.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 6);
    }
    return s;
}
static float f768(float *a, int n)
{
    float s = 768.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 771.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 7);
    }
    return s;
}
static float f769(float *a, int n)
{
    float s = 769.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 772.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 8);
    }
    return s;
}
static float f770(float *a, int n)
{
    float s = 770.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 773.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 2);
    }
    return s;
}
static float f771(float *a, int n)
{
    float s = 771.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 774.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 3);
    }
    return s;
}
static float f772(float *a, int n)
{
    float s = 772.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 775.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 4);
    }
    return s;
}
static float f773(float *a, int n)
{
    float s = 773.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 776.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 5);
    }
    return s;
}
static float f774(float *a, int n)
{
    float s = 774.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 777.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 6);
    }
    return s;
}
static float f775(float *a, int n)
{
    float s = 775.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 778.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 7);
    }
    return s;
}
static float f776(float *a, int n)
{
    float s = 776.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 779.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 8);
    }
    return s;
}
static float f777(float *a, int n)
{
    float s = 777.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 780.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 2);
    }
    return s;
}
static float f778(float *a, int n)
{
    float s = 778.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 781.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 3);
    }
    return s;
}
static float f779(float *a, int n)
{
    float s = 779.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 782.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 4);
    }
    return s;
}
static float f780(float *a, int n)
{
    float s = 780.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 783.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 5);
    }
    return s;
}
static float f781(float *a, int n)
{
    float s = 781.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 784.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 6);
    }
    return s;
}
static float f782(float *a, int n)
{
    float s = 782.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 785.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 7);
    }
    return s;
}
static float f783(float *a, int n)
{
    float s = 783.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 786.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 8);
    }
    return s;
}
static float f784(float *a, int n)
{
    float s = 784.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 787.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 2);
    }
    return s;
}
static float f785(float *a, int n)
{
    float s = 785.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 788.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 3);
    }
    return s;
}
static float f786(float *a, int n)
{
    float s = 786.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 789.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 4);
    }
    return s;
}
static float f787(float *a, int n)
{
    float s = 787.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 790.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 5);
    }
    return s;
}
static float f788(float *a, int n)
{
    float s = 788.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 791.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 6);
    }
    return s;
}
static float f789(float *a, int n)
{
    float s = 789.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 792.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 7);
    }
    return s;
}
static float f790(float *a, int n)
{
    float s = 790.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 793.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 8);
    }
    return s;
}
static float f791(float *a, int n)
{
    float s = 791.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 794.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 2);
    }
    return s;
}
static float f792(float *a, int n)
{
    float s = 792.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 795.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 3);
    }
    return s;
}
static float f793(float *a, int n)
{
    float s = 793.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 796.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 4);
    }
    return s;
}
static float f794(float *a, int n)
{
    float s = 794.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 797.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 5);
    }
    return s;
}
static float f795(float *a, int n)
{
    float s = 795.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 798.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 6);
    }
    return s;
}
static float f796(float *a, int n)
{
    float s = 796.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 799.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 7);
    }
    return s;
}
static float f797(float *a, int n)
{
    float s = 797.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 800.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 8);
    }
    return s;
}
static float f798(float *a, int n)
{
    float s = 798.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 801.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 2);
    }
    return s;
}
static float f799(float *a, int n)
{
    float s = 799.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 802.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 3);
    }
    return s;
}
static float f800(float *a, int n)
{
    float s = 800.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 803.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 4);
    }
    return s;
}
static float f801(float *a, int n)
{
    float s = 801.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 804.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 5);
    }
    return s;
}
static float f802(float *a, int n)
{
    float s = 802.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 805.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 6);
    }
    return s;
}
static float f803(float *a, int n)
{
    float s = 803.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 806.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 7);
    }
    return s;
}
static float f804(float *a, int n)
{
    float s = 804.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 807.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 8);
    }
    return s;
}
static float f805(float *a, int n)
{
    float s = 805.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 808.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 2);
    }
    return s;
}
static float f806(float *a, int n)
{
    float s = 806.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 809.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 3);
    }
    return s;
}
static float f807(float *a, int n)
{
    float s = 807.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 810.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 4);
    }
    return s;
}
static float f808(float *a, int n)
{
    float s = 808.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 811.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 5);
    }
    return s;
}
static float f809(float *a, int n)
{
    float s = 809.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 812.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 6);
    }
    return s;
}
static float f810(float *a, int n)
{
    float s = 810.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 813.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 7);
    }
    return s;
}
static float f811(float *a, int n)
{
    float s = 811.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 814.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 8);
    }
    return s;
}
static float f812(float *a, int n)
{
    float s = 812.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 815.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 2);
    }
    return s;
}
static float f813(float *a, int n)
{
    float s = 813.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 816.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 3);
    }
    return s;
}
static float f814(float *a, int n)
{
    float s = 814.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 817.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 4);
    }
    return s;
}
static float f815(float *a, int n)
{
    float s = 815.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 818.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 5);
    }
    return s;
}
static float f816(float *a, int n)
{
    float s = 816.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 819.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 6);
    }
    return s;
}
static float f817(float *a, int n)
{
    float s = 817.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 820.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 7);
    }
    return s;
}
static float f818(float *a, int n)
{
    float s = 818.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 821.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 8);
    }
    return s;
}
static float f819(float *a, int n)
{
    float s = 819.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 822.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 2);
    }
    return s;
}
static float f820(float *a, int n)
{
    float s = 820.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 823.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 3);
    }
    return s;
}
static float f821(float *a, int n)
{
    float s = 821.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 824.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 4);
    }
    return s;
}
static float f822(float *a, int n)
{
    float s = 822.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 825.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 5);
    }
    return s;
}
static float f823(float *a, int n)
{
    float s = 823.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 826.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 6);
    }
    return s;
}
static float f824(float *a, int n)
{
    float s = 824.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 827.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 7);
    }
    return s;
}
static float f825(float *a, int n)
{
    float s = 825.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 828.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 8);
    }
    return s;
}
static float f826(float *a, int n)
{
    float s = 826.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 829.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 2);
    }
    return s;
}
static float f827(float *a, int n)
{
    float s = 827.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 830.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 3);
    }
    return s;
}
static float f828(float *a, int n)
{
    float s = 828.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 831.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 4);
    }
    return s;
}
static float f829(float *a, int n)
{
    float s = 829.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 832.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 5);
    }
    return s;
}
static float f830(float *a, int n)
{
    float s = 830.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 833.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 6);
    }
    return s;
}
static float f831(float *a, int n)
{
    float s = 831.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 834.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 7);
    }
    return s;
}
static float f832(float *a, int n)
{
    float s = 832.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 835.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 8);
    }
    return s;
}
static float f833(float *a, int n)
{
    float s = 833.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 836.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 2);
    }
    return s;
}
static float f834(float *a, int n)
{
    float s = 834.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 837.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 3);
    }
    return s;
}
static float f835(float *a, int n)
{
    float s = 835.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 838.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 4);
    }
    return s;
}
static float f836(float *a, int n)
{
    float s = 836.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 839.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 5);
    }
    return s;
}
static float f837(float *a, int n)
{
    float s = 837.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 840.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 6);
    }
    return s;
}
static float f838(float *a, int n)
{
    float s = 838.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 841.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 7);
    }
    return s;
}
static float f839(float *a, int n)
{
    float s = 839.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 842.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 8);
    }
    return s;
}
static float f840(float *a, int n)
{
    float s = 840.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 843.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 2);
    }
    return s;
}
static float f841(float *a, int n)
{
    float s = 841.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 844.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 3);
    }
    return s;
}
static float f842(float *a, int n)
{
    float s = 842.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 845.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 4);
    }
    return s;
}
static float f843(float *a, int n)
{
    float s = 843.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 846.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 5);
    }
    return s;
}
static float f844(float *a, int n)
{
    float s = 844.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 847.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 6);
    }
    return s;
}
static float f845(float *a, int n)
{
    float s = 845.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 848.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 7);
    }
    return s;
}
static float f846(float *a, int n)
{
    float s = 846.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 849.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 8);
    }
    return s;
}
static float f847(float *a, int n)
{
    float s = 847.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 850.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 2);
    }
    return s;
}
static float f848(float *a, int n)
{
    float s = 848.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 851.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 3);
    }
    return s;
}
static float f849(float *a, int n)
{
    float s = 849.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 852.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 4);
    }
    return s;
}
static float f850(float *a, int n)
{
    float s = 850.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 853.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 5);
    }
    return s;
}
static float f851(float *a, int n)
{
    float s = 851.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 854.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 6);
    }
    return s;
}
static float f852(float *a, int n)
{
    float s = 852.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 855.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 7);
    }
    return s;
}
static float f853(float *a, int n)
{
    float s = 853.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 856.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 8);
    }
    return s;
}
static float f854(float *a, int n)
{
    float s = 854.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 857.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 2);
    }
    return s;
}
static float f855(float *a, int n)
{
    float s = 855.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 858.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 3);
    }
    return s;
}
static float f856(float *a, int n)
{
    float s = 856.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 859.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 4);
    }
    return s;
}
static float f857(float *a, int n)
{
    float s = 857.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 860.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 5);
    }
    return s;
}
static float f858(float *a, int n)
{
    float s = 858.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 861.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 6);
    }
    return s;
}
static float f859(float *a, int n)
{
    float s = 859.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 862.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 7);
    }
    return s;
}
static float f860(float *a, int n)
{
    float s = 860.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 863.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 8);
    }
    return s;
}
static float f861(float *a, int n)
{
    float s = 861.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 864.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 2);
    }
    return s;
}
static float f862(float *a, int n)
{
    float s = 862.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 865.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 3);
    }
    return s;
}
static float f863(float *a, int n)
{
    float s = 863.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 866.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 4);
    }
    return s;
}
static float f864(float *a, int n)
{
    float s = 864.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 867.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 5);
    }
    return s;
}
static float f865(float *a, int n)
{
    float s = 865.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 868.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 6);
    }
    return s;
}
static float f866(float *a, int n)
{
    float s = 866.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 869.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 7);
    }
    return s;
}
static float f867(float *a, int n)
{
    float s = 867.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 870.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 8);
    }
    return s;
}
static float f868(float *a, int n)
{
    float s = 868.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 871.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 2);
    }
    return s;
}
static float f869(float *a, int n)
{
    float s = 869.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 872.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 3);
    }
    return s;
}
static float f870(float *a, int n)
{
    float s = 870.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 873.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 4);
    }
    return s;
}
static float f871(float *a, int n)
{
    float s = 871.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 874.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 5);
    }
    return s;
}
static float f872(float *a, int n)
{
    float s = 872.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 875.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 6);
    }
    return s;
}
static float f873(float *a, int n)
{
    float s = 873.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 876.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 7);
    }
    return s;
}
static float f874(float *a, int n)
{
    float s = 874.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 877.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 8);
    }
    return s;
}
static float f875(float *a, int n)
{
    float s = 875.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 878.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 2);
    }
    return s;
}
static float f876(float *a, int n)
{
    float s = 876.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 879.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 3);
    }
    return s;
}
static float f877(float *a, int n)
{
    float s = 877.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 880.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 4);
    }
    return s;
}
static float f878(float *a, int n)
{
    float s = 878.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 881.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 5);
    }
    return s;
}
static float f879(float *a, int n)
{
    float s = 879.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 882.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 6);
    }
    return s;
}
static float f880(float *a, int n)
{
    float s = 880.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 883.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 7);
    }
    return s;
}
static float f881(float *a, int n)
{
    float s = 881.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 884.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 8);
    }
    return s;
}
static float f882(float *a, int n)
{
    float s = 882.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 885.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 2);
    }
    return s;
}
static float f883(float *a, int n)
{
    float s = 883.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 886.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 3);
    }
    return s;
}
static float f884(float *a, int n)
{
    float s = 884.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 887.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 4);
    }
    return s;
}
static float f885(float *a, int n)
{
    float s = 885.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 888.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 5);
    }
    return s;
}
static float f886(float *a, int n)
{
    float s = 886.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 889.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 6);
    }
    return s;
}
static float f887(float *a, int n)
{
    float s = 887.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 890.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 7);
    }
    return s;
}
static float f888(float *a, int n)
{
    float s = 888.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 891.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 8);
    }
    return s;
}
static float f889(float *a, int n)
{
    float s = 889.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 892.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 2);
    }
    return s;
}
static float f890(float *a, int n)
{
    float s = 890.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 893.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 3);
    }
    return s;
}
static float f891(float *a, int n)
{
    float s = 891.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 894.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 4);
    }
    return s;
}
static float f892(float *a, int n)
{
    float s = 892.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 895.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 5);
    }
    return s;
}
static float f893(float *a, int n)
{
    float s = 893.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 896.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 6);
    }
    return s;
}
static float f894(float *a, int n)
{
    float s = 894.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 897.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 7);
    }
    return s;
}
static float f895(float *a, int n)
{
    float s = 895.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 898.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 8);
    }
    return s;
}
static float f896(float *a, int n)
{
    float s = 896.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 899.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 2);
    }
    return s;
}
static float f897(float *a, int n)
{
    float s = 897.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 900.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 3);
    }
    return s;
}
static float f898(float *a, int n)
{
    float s = 898.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 901.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 4);
    }
    return s;
}
static float f899(float *a, int n)
{
    float s = 899.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 902.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 5);
    }
    return s;
}
static float f900(float *a, int n)
{
    float s = 900.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 903.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 6);
    }
    return s;
}
static float f901(float *a, int n)
{
    float s = 901.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 904.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 7);
    }
    return s;
}
static float f902(float *a, int n)
{
    float s = 902.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 905.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 8);
    }
    return s;
}
static float f903(float *a, int n)
{
    float s = 903.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 906.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 2);
    }
    return s;
}
static float f904(float *a, int n)
{
    float s = 904.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 907.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 3);
    }
    return s;
}
static float f905(float *a, int n)
{
    float s = 905.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 908.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 4);
    }
    return s;
}
static float f906(float *a, int n)
{
    float s = 906.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 909.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 5);
    }
    return s;
}
static float f907(float *a, int n)
{
    float s = 907.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 910.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 6);
    }
    return s;
}
static float f908(float *a, int n)
{
    float s = 908.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 911.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 7);
    }
    return s;
}
static float f909(float *a, int n)
{
    float s = 909.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 912.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 8);
    }
    return s;
}
static float f910(float *a, int n)
{
    float s = 910.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 913.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 2);
    }
    return s;
}
static float f911(float *a, int n)
{
    float s = 911.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 914.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 3);
    }
    return s;
}
static float f912(float *a, int n)
{
    float s = 912.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 915.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 4);
    }
    return s;
}
static float f913(float *a, int n)
{
    float s = 913.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 916.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 5);
    }
    return s;
}
static float f914(float *a, int n)
{
    float s = 914.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 917.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 6);
    }
    return s;
}
static float f915(float *a, int n)
{
    float s = 915.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 918.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 7);
    }
    return s;
}
static float f916(float *a, int n)
{
    float s = 916.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 919.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 8);
    }
    return s;
}
static float f917(float *a, int n)
{
    float s = 917.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 920.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 2);
    }
    return s;
}
static float f918(float *a, int n)
{
    float s = 918.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 921.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 3);
    }
    return s;
}
static float f919(float *a, int n)
{
    float s = 919.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 922.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 4);
    }
    return s;
}
static float f920(float *a, int n)
{
    float s = 920.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 923.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 5);
    }
    return s;
}
static float f921(float *a, int n)
{
    float s = 921.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 924.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 6);
    }
    return s;
}
static float f922(float *a, int n)
{
    float s = 922.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 925.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 7);
    }
    return s;
}
static float f923(float *a, int n)
{
    float s = 923.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 926.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 8);
    }
    return s;
}
static float f924(float *a, int n)
{
    float s = 924.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 927.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 2);
    }
    return s;
}
static float f925(float *a, int n)
{
    float s = 925.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 928.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 3);
    }
    return s;
}
static float f926(float *a, int n)
{
    float s = 926.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 929.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 4);
    }
    return s;
}
static float f927(float *a, int n)
{
    float s = 927.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 930.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 5);
    }
    return s;
}
static float f928(float *a, int n)
{
    float s = 928.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 931.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 6);
    }
    return s;
}
static float f929(float *a, int n)
{
    float s = 929.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 932.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 7);
    }
    return s;
}
static float f930(float *a, int n)
{
    float s = 930.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 933.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 8);
    }
    return s;
}
static float f931(float *a, int n)
{
    float s = 931.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 934.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 2);
    }
    return s;
}
static float f932(float *a, int n)
{
    float s = 932.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 935.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 3);
    }
    return s;
}
static float f933(float *a, int n)
{
    float s = 933.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 936.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 4);
    }
    return s;
}
static float f934(float *a, int n)
{
    float s = 934.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 937.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 5);
    }
    return s;
}
static float f935(float *a, int n)
{
    float s = 935.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 938.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 6);
    }
    return s;
}
static float f936(float *a, int n)
{
    float s = 936.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 939.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 7);
    }
    return s;
}
static float f937(float *a, int n)
{
    float s = 937.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 940.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 8);
    }
    return s;
}
static float f938(float *a, int n)
{
    float s = 938.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 941.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 2);
    }
    return s;
}
static float f939(float *a, int n)
{
    float s = 939.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 942.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 3);
    }
    return s;
}
static float f940(float *a, int n)
{
    float s = 940.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 943.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 4);
    }
    return s;
}
static float f941(float *a, int n)
{
    float s = 941.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 944.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 5);
    }
    return s;
}
static float f942(float *a, int n)
{
    float s = 942.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 945.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 6);
    }
    return s;
}
static float f943(float *a, int n)
{
    float s = 943.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 946.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 7);
    }
    return s;
}
static float f944(float *a, int n)
{
    float s = 944.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 947.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 8);
    }
    return s;
}
static float f945(float *a, int n)
{
    float s = 945.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 948.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 2);
    }
    return s;
}
static float f946(float *a, int n)
{
    float s = 946.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 949.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 3);
    }
    return s;
}
static float f947(float *a, int n)
{
    float s = 947.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 950.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 4);
    }
    return s;
}
static float f948(float *a, int n)
{
    float s = 948.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 951.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 5);
    }
    return s;
}
static float f949(float *a, int n)
{
    float s = 949.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 952.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 6);
    }
    return s;
}
static float f950(float *a, int n)
{
    float s = 950.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 953.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 7);
    }
    return s;
}
static float f951(float *a, int n)
{
    float s = 951.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 954.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 8);
    }
    return s;
}
static float f952(float *a, int n)
{
    float s = 952.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 955.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 2);
    }
    return s;
}
static float f953(float *a, int n)
{
    float s = 953.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 956.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 3);
    }
    return s;
}
static float f954(float *a, int n)
{
    float s = 954.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 957.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 4);
    }
    return s;
}
static float f955(float *a, int n)
{
    float s = 955.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 958.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 5);
    }
    return s;
}
static float f956(float *a, int n)
{
    float s = 956.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 959.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 6);
    }
    return s;
}
static float f957(float *a, int n)
{
    float s = 957.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 960.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 7);
    }
    return s;
}
static float f958(float *a, int n)
{
    float s = 958.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 961.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 8);
    }
    return s;
}
static float f959(float *a, int n)
{
    float s = 959.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 962.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 2);
    }
    return s;
}
static float f960(float *a, int n)
{
    float s = 960.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 963.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 3);
    }
    return s;
}
static float f961(float *a, int n)
{
    float s = 961.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 964.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 4);
    }
    return s;
}
static float f962(float *a, int n)
{
    float s = 962.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 965.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 5);
    }
    return s;
}
static float f963(float *a, int n)
{
    float s = 963.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 966.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 6);
    }
    return s;
}
static float f964(float *a, int n)
{
    float s = 964.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 967.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 7);
    }
    return s;
}
static float f965(float *a, int n)
{
    float s = 965.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 968.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 8);
    }
    return s;
}
static float f966(float *a, int n)
{
    float s = 966.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 969.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 2);
    }
    return s;
}
static float f967(float *a, int n)
{
    float s = 967.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 970.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 3);
    }
    return s;
}
static float f968(float *a, int n)
{
    float s = 968.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 971.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 4);
    }
    return s;
}
static float f969(float *a, int n)
{
    float s = 969.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 972.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 5);
    }
    return s;
}
static float f970(float *a, int n)
{
    float s = 970.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 973.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 6);
    }
    return s;
}
static float f971(float *a, int n)
{
    float s = 971.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 974.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 7);
    }
    return s;
}
static float f972(float *a, int n)
{
    float s = 972.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 975.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 8);
    }
    return s;
}
static float f973(float *a, int n)
{
    float s = 973.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 976.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 2);
    }
    return s;
}
static float f974(float *a, int n)
{
    float s = 974.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 977.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 3);
    }
    return s;
}
static float f975(float *a, int n)
{
    float s = 975.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 978.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 4);
    }
    return s;
}
static float f976(float *a, int n)
{
    float s = 976.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 979.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 5);
    }
    return s;
}
static float f977(float *a, int n)
{
    float s = 977.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 980.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 6);
    }
    return s;
}
static float f978(float *a, int n)
{
    float s = 978.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 981.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 7);
    }
    return s;
}
static float f979(float *a, int n)
{
    float s = 979.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 982.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 8);
    }
    return s;
}
static float f980(float *a, int n)
{
    float s = 980.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 983.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 2);
    }
    return s;
}
static float f981(float *a, int n)
{
    float s = 981.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 984.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 3);
    }
    return s;
}
static float f982(float *a, int n)
{
    float s = 982.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 985.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 4);
    }
    return s;
}
static float f983(float *a, int n)
{
    float s = 983.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 986.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 5);
    }
    return s;
}
static float f984(float *a, int n)
{
    float s = 984.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 987.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 6);
    }
    return s;
}
static float f985(float *a, int n)
{
    float s = 985.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 988.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 7);
    }
    return s;
}
static float f986(float *a, int n)
{
    float s = 986.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 989.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 8);
    }
    return s;
}
static float f987(float *a, int n)
{
    float s = 987.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 990.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 2);
    }
    return s;
}
static float f988(float *a, int n)
{
    float s = 988.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 991.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 3);
    }
    return s;
}
static float f989(float *a, int n)
{
    float s = 989.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 992.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 4);
    }
    return s;
}
static float f990(float *a, int n)
{
    float s = 990.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 993.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 5);
    }
    return s;
}
static float f991(float *a, int n)
{
    float s = 991.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 994.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 6);
    }
    return s;
}
static float f992(float *a, int n)
{
    float s = 992.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 995.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 7);
    }
    return s;
}
static float f993(float *a, int n)
{
    float s = 993.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 996.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 8);
    }
    return s;
}
static float f994(float *a, int n)
{
    float s = 994.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 997.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 2);
    }
    return s;
}
static float f995(float *a, int n)
{
    float s = 995.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 998.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 3);
    }
    return s;
}
static float f996(float *a, int n)
{
    float s = 996.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 999.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 4);
    }
    return s;
}
static float f997(float *a, int n)
{
    float s = 997.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 1000.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 5);
    }
    return s;
}
static float f998(float *a, int n)
{
    float s = 998.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 1001.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 6);
    }
    return s;
}
static float f999(float *a, int n)
{
    float s = 999.0f;
    for (int j = 0; j < n; j++) {
        a[j] = a[j] * 0.5f + s;
        if (a[j] > 1002.0f) s -= a[j] * 0.25f;
        else s += (float)(j % 7);
    }
    return s;
}
__attribute__((visibility("default"))) float fat_entry(float *a,int n)
{
    float s = 0;
    s += f0(a, n);
    s += f1(a, n);
    s += f2(a, n);
    s += f3(a, n);
    s += f4(a, n);
    s += f5(a, n);
    s += f6(a, n);
    s += f7(a, n);
    s += f8(a, n);
    s += f9(a, n);
    s += f10(a, n);
    s += f11(a, n);
    s += f12(a, n);
    s += f13(a, n);
    s += f14(a, n);
    s += f15(a, n);
    s += f16(a, n);
    s += f17(a, n);
    s += f18(a, n);
    s += f19(a, n);
    s += f20(a, n);
    s += f21(a, n);
    s += f22(a, n);
    s += f23(a, n);
    s += f24(a, n);
    s += f25(a, n);
    s += f26(a, n);
    s += f27(a, n);
    s += f28(a, n);
    s += f29(a, n);
    s += f30(a, n);
    s += f31(a, n);
    s += f32(a, n);
    s += f33(a, n);
    s += f34(a, n);
    s += f35(a, n);
    s += f36(a, n);
    s += f37(a, n);
    s += f38(a, n);
    s += f39(a, n);
    s += f40(a, n);
    s += f41(a, n);
    s += f42(a, n);
    s += f43(a, n);
    s += f44(a, n);
    s += f45(a, n);
    s += f46(a, n);
    s += f47(a, n);
    s += f48(a, n);
    s += f49(a, n);
    s += f50(a, n);
    s += f51(a, n);
    s += f52(a, n);
    s += f53(a, n);
    s += f54(a, n);
    s += f55(a, n);
    s += f56(a, n);
    s += f57(a, n);
    s += f58(a, n);
    s += f59(a, n);
    s += f60(a, n);
    s += f61(a, n);
    s += f62(a, n);
    s += f63(a, n);
    s += f64(a, n);
    s += f65(a, n);
    s += f66(a, n);
    s += f67(a, n);
    s += f68(a, n);
    s += f69(a, n);
    s += f70(a, n);
    s += f71(a, n);
    s += f72(a, n);
    s += f73(a, n);
    s += f74(a, n);
    s += f75(a, n);
    s += f76(a, n);
    s += f77(a, n);
    s += f78(a, n);
    s += f79(a, n);
    s += f80(a, n);
    s += f81(a, n);
    s += f82(a, n);
    s += f83(a, n);
    s += f84(a, n);
    s += f85(a, n);
    s += f86(a, n);
    s += f87(a, n);
    s += f88(a, n);
    s += f89(a, n);
    s += f90(a, n);
    s += f91(a, n);
    s += f92(a, n);
    s += f93(a, n);
    s += f94(a, n);
    s += f95(a, n);
    s += f96(a, n);
    s += f97(a, n);
    s += f98(a, n);
    s += f99(a, n);
    s += f100(a, n);
    s += f101(a, n);
    s += f102(a, n);
    s += f103(a, n);
    s += f104(a, n);
    s += f105(a, n);
    s += f106(a, n);
    s += f107(a, n);
    s += f108(a, n);
    s += f109(a, n);
    s += f110(a, n);
    s += f111(a, n);
    s += f112(a, n);
    s += f113(a, n);
    s += f114(a, n);
    s += f115(a, n);
    s += f116(a, n);
    s += f117(a, n);
    s += f118(a, n);
    s += f119(a, n);
    s += f120(a, n);
    s += f121(a, n);
    s += f122(a, n);
    s += f123(a, n);
    s += f124(a, n);
    s += f125(a, n);
    s += f126(a, n);
    s += f127(a, n);
    s += f128(a, n);
    s += f129(a, n);
    s += f130(a, n);
    s += f131(a, n);
    s += f132(a, n);
    s += f133(a, n);
    s += f134(a, n);
    s += f135(a, n);
    s += f136(a, n);
    s += f137(a, n);
    s += f138(a, n);
    s += f139(a, n);
    s += f140(a, n);
    s += f141(a, n);
    s += f142(a, n);
    s += f143(a, n);
    s += f144(a, n);
    s += f145(a, n);
    s += f146(a, n);
    s += f147(a, n);
    s += f148(a, n);
    s += f149(a, n);
    s += f150(a, n);
    s += f151(a, n);
    s += f152(a, n);
    s += f153(a, n);
    s += f154(a, n);
    s += f155(a, n);
    s += f156(a, n);
    s += f157(a, n);
    s += f158(a, n);
    s += f159(a, n);
    s += f160(a, n);
    s += f161(a, n);
    s += f162(a, n);
    s += f163(a, n);
    s += f164(a, n);
    s += f165(a, n);
    s += f166(a, n);
    s += f167(a, n);
    s += f168(a, n);
    s += f169(a, n);
    s += f170(a, n);
    s += f171(a, n);
    s += f172(a, n);
    s += f173(a, n);
    s += f174(a, n);
    s += f175(a, n);
    s += f176(a, n);
    s += f177(a, n);
    s += f178(a, n);
    s += f179(a, n);
    s += f180(a, n);
    s += f181(a, n);
    s += f182(a, n);
    s += f183(a, n);
    s += f184(a, n);
    s += f185(a, n);
    s += f186(a, n);
    s += f187(a, n);
    s += f188(a, n);
    s += f189(a, n);
    s += f190(a, n);
    s += f191(a, n);
    s += f192(a, n);
    s += f193(a, n);
    s += f194(a, n);
    s += f195(a, n);
    s += f196(a, n);
    s += f197(a, n);
    s += f198(a, n);
    s += f199(a, n);
    s += f200(a, n);
    s += f201(a, n);
    s += f202(a, n);
    s += f203(a, n);
    s += f204(a, n);
    s += f205(a, n);
    s += f206(a, n);
    s += f207(a, n);
    s += f208(a, n);
    s += f209(a, n);
    s += f210(a, n);
    s += f211(a, n);
    s += f212(a, n);
    s += f213(a, n);
    s += f214(a, n);
    s += f215(a, n);
    s += f216(a, n);
    s += f217(a, n);
    s += f218(a, n);
    s += f219(a, n);
    s += f220(a, n);
    s += f221(a, n);
    s += f222(a, n);
    s += f223(a, n);
    s += f224(a, n);
    s += f225(a, n);
    s += f226(a, n);
    s += f227(a, n);
    s += f228(a, n);
    s += f229(a, n);
    s += f230(a, n);
    s += f231(a, n);
    s += f232(a, n);
    s += f233(a, n);
    s += f234(a, n);
    s += f235(a, n);
    s += f236(a, n);
    s += f237(a, n);
    s += f238(a, n);
    s += f239(a, n);
    s += f240(a, n);
    s += f241(a, n);
    s += f242(a, n);
    s += f243(a, n);
    s += f244(a, n);
    s += f245(a, n);
    s += f246(a, n);
    s += f247(a, n);
    s += f248(a, n);
    s += f249(a, n);
    s += f250(a, n);
    s += f251(a, n);
    s += f252(a, n);
    s += f253(a, n);
    s += f254(a, n);
    s += f255(a, n);
    s += f256(a, n);
    s += f257(a, n);
    s += f258(a, n);
    s += f259(a, n);
    s += f260(a, n);
    s += f261(a, n);
    s += f262(a, n);
    s += f263(a, n);
    s += f264(a, n);
    s += f265(a, n);
    s += f266(a, n);
    s += f267(a, n);
    s += f268(a, n);
    s += f269(a, n);
    s += f270(a, n);
    s += f271(a, n);
    s += f272(a, n);
    s += f273(a, n);
    s += f274(a, n);
    s += f275(a, n);
    s += f276(a, n);
    s += f277(a, n);
    s += f278(a, n);
    s += f279(a, n);
    s += f280(a, n);
    s += f281(a, n);
    s += f282(a, n);
    s += f283(a, n);
    s += f284(a, n);
    s += f285(a, n);
    s += f286(a, n);
    s += f287(a, n);
    s += f288(a, n);
    s += f289(a, n);
    s += f290(a, n);
    s += f291(a, n);
    s += f292(a, n);
    s += f293(a, n);
    s += f294(a, n);
    s += f295(a, n);
    s += f296(a, n);
    s += f297(a, n);
    s += f298(a, n);
    s += f299(a, n);
    s += f300(a, n);
    s += f301(a, n);
    s += f302(a, n);
    s += f303(a, n);
    s += f304(a, n);
    s += f305(a, n);
    s += f306(a, n);
    s += f307(a, n);
    s += f308(a, n);
    s += f309(a, n);
    s += f310(a, n);
    s += f311(a, n);
    s += f312(a, n);
    s += f313(a, n);
    s += f314(a, n);
    s += f315(a, n);
    s += f316(a, n);
    s += f317(a, n);
    s += f318(a, n);
    s += f319(a, n);
    s += f320(a, n);
    s += f321(a, n);
    s += f322(a, n);
    s += f323(a, n);
    s += f324(a, n);
    s += f325(a, n);
    s += f326(a, n);
    s += f327(a, n);
    s += f328(a, n);
    s += f329(a, n);
    s += f330(a, n);
    s += f331(a, n);
    s += f332(a, n);
    s += f333(a, n);
    s += f334(a, n);
    s += f335(a, n);
    s += f336(a, n);
    s += f337(a, n);
    s += f338(a, n);
    s += f339(a, n);
    s += f340(a, n);
    s += f341(a, n);
    s += f342(a, n);
    s += f343(a, n);
    s += f344(a, n);
    s += f345(a, n);
    s += f346(a, n);
    s += f347(a, n);
    s += f348(a, n);
    s += f349(a, n);
    s += f350(a, n);
    s += f351(a, n);
    s += f352(a, n);
    s += f353(a, n);
    s += f354(a, n);
    s += f355(a, n);
    s += f356(a, n);
    s += f357(a, n);
    s += f358(a, n);
    s += f359(a, n);
    s += f360(a, n);
    s += f361(a, n);
    s += f362(a, n);
    s += f363(a, n);
    s += f364(a, n);
    s += f365(a, n);
    s += f366(a, n);
    s += f367(a, n);
    s += f368(a, n);
    s += f369(a, n);
    s += f370(a, n);
    s += f371(a, n);
    s += f372(a, n);
    s += f373(a, n);
    s += f374(a, n);
    s += f375(a, n);
    s += f376(a, n);
    s += f377(a, n);
    s += f378(a, n);
    s += f379(a, n);
    s += f380(a, n);
    s += f381(a, n);
    s += f382(a, n);
    s += f383(a, n);
    s += f384(a, n);
    s += f385(a, n);
    s += f386(a, n);
    s += f387(a, n);
    s += f388(a, n);
    s += f389(a, n);
    s += f390(a, n);
    s += f391(a, n);
    s += f392(a, n);
    s += f393(a, n);
    s += f394(a, n);
    s += f395(a, n);
    s += f396(a, n);
    s += f397(a, n);
    s += f398(a, n);
    s += f399(a, n);
    s += f400(a, n);
    s += f401(a, n);
    s += f402(a, n);
    s += f403(a, n);
    s += f404(a, n);
    s += f405(a, n);
    s += f406(a, n);
    s += f407(a, n);
    s += f408(a, n);
    s += f409(a, n);
    s += f410(a, n);
    s += f411(a, n);
    s += f412(a, n);
    s += f413(a, n);
    s += f414(a, n);
    s += f415(a, n);
    s += f416(a, n);
    s += f417(a, n);
    s += f418(a, n);
    s += f419(a, n);
    s += f420(a, n);
    s += f421(a, n);
    s += f422(a, n);
    s += f423(a, n);
    s += f424(a, n);
    s += f425(a, n);
    s += f426(a, n);
    s += f427(a, n);
    s += f428(a, n);
    s += f429(a, n);
    s += f430(a, n);
    s += f431(a, n);
    s += f432(a, n);
    s += f433(a, n);
    s += f434(a, n);
    s += f435(a, n);
    s += f436(a, n);
    s += f437(a, n);
    s += f438(a, n);
    s += f439(a, n);
    s += f440(a, n);
    s += f441(a, n);
    s += f442(a, n);
    s += f443(a, n);
    s += f444(a, n);
    s += f445(a, n);
    s += f446(a, n);
    s += f447(a, n);
    s += f448(a, n);
    s += f449(a, n);
    s += f450(a, n);
    s += f451(a, n);
    s += f452(a, n);
    s += f453(a, n);
    s += f454(a, n);
    s += f455(a, n);
    s += f456(a, n);
    s += f457(a, n);
    s += f458(a, n);
    s += f459(a, n);
    s += f460(a, n);
    s += f461(a, n);
    s += f462(a, n);
    s += f463(a, n);
    s += f464(a, n);
    s += f465(a, n);
    s += f466(a, n);
    s += f467(a, n);
    s += f468(a, n);
    s += f469(a, n);
    s += f470(a, n);
    s += f471(a, n);
    s += f472(a, n);
    s += f473(a, n);
    s += f474(a, n);
    s += f475(a, n);
    s += f476(a, n);
    s += f477(a, n);
    s += f478(a, n);
    s += f479(a, n);
    s += f480(a, n);
    s += f481(a, n);
    s += f482(a, n);
    s += f483(a, n);
    s += f484(a, n);
    s += f485(a, n);
    s += f486(a, n);
    s += f487(a, n);
    s += f488(a, n);
    s += f489(a, n);
    s += f490(a, n);
    s += f491(a, n);
    s += f492(a, n);
    s += f493(a, n);
    s += f494(a, n);
    s += f495(a, n);
    s += f496(a, n);
    s += f497(a, n);
    s += f498(a, n);
    s += f499(a, n);
    s += f500(a, n);
    s += f501(a, n);
    s += f502(a, n);
    s += f503(a, n);
    s += f504(a, n);
    s += f505(a, n);
    s += f506(a, n);
    s += f507(a, n);
    s += f508(a, n);
    s += f509(a, n);
    s += f510(a, n);
    s += f511(a, n);
    s += f512(a, n);
    s += f513(a, n);
    s += f514(a, n);
    s += f515(a, n);
    s += f516(a, n);
    s += f517(a, n);
    s += f518(a, n);
    s += f519(a, n);
    s += f520(a, n);
    s += f521(a, n);
    s += f522(a, n);
    s += f523(a, n);
    s += f524(a, n);
    s += f525(a, n);
    s += f526(a, n);
    s += f527(a, n);
    s += f528(a, n);
    s += f529(a, n);
    s += f530(a, n);
    s += f531(a, n);
    s += f532(a, n);
    s += f533(a, n);
    s += f534(a, n);
    s += f535(a, n);
    s += f536(a, n);
    s += f537(a, n);
    s += f538(a, n);
    s += f539(a, n);
    s += f540(a, n);
    s += f541(a, n);
    s += f542(a, n);
    s += f543(a, n);
    s += f544(a, n);
    s += f545(a, n);
    s += f546(a, n);
    s += f547(a, n);
    s += f548(a, n);
    s += f549(a, n);
    s += f550(a, n);
    s += f551(a, n);
    s += f552(a, n);
    s += f553(a, n);
    s += f554(a, n);
    s += f555(a, n);
    s += f556(a, n);
    s += f557(a, n);
    s += f558(a, n);
    s += f559(a, n);
    s += f560(a, n);
    s += f561(a, n);
    s += f562(a, n);
    s += f563(a, n);
    s += f564(a, n);
    s += f565(a, n);
    s += f566(a, n);
    s += f567(a, n);
    s += f568(a, n);
    s += f569(a, n);
    s += f570(a, n);
    s += f571(a, n);
    s += f572(a, n);
    s += f573(a, n);
    s += f574(a, n);
    s += f575(a, n);
    s += f576(a, n);
    s += f577(a, n);
    s += f578(a, n);
    s += f579(a, n);
    s += f580(a, n);
    s += f581(a, n);
    s += f582(a, n);
    s += f583(a, n);
    s += f584(a, n);
    s += f585(a, n);
    s += f586(a, n);
    s += f587(a, n);
    s += f588(a, n);
    s += f589(a, n);
    s += f590(a, n);
    s += f591(a, n);
    s += f592(a, n);
    s += f593(a, n);
    s += f594(a, n);
    s += f595(a, n);
    s += f596(a, n);
    s += f597(a, n);
    s += f598(a, n);
    s += f599(a, n);
    s += f600(a, n);
    s += f601(a, n);
    s += f602(a, n);
    s += f603(a, n);
    s += f604(a, n);
    s += f605(a, n);
    s += f606(a, n);
    s += f607(a, n);
    s += f608(a, n);
    s += f609(a, n);
    s += f610(a, n);
    s += f611(a, n);
    s += f612(a, n);
    s += f613(a, n);
    s += f614(a, n);
    s += f615(a, n);
    s += f616(a, n);
    s += f617(a, n);
    s += f618(a, n);
    s += f619(a, n);
    s += f620(a, n);
    s += f621(a, n);
    s += f622(a, n);
    s += f623(a, n);
    s += f624(a, n);
    s += f625(a, n);
    s += f626(a, n);
    s += f627(a, n);
    s += f628(a, n);
    s += f629(a, n);
    s += f630(a, n);
    s += f631(a, n);
    s += f632(a, n);
    s += f633(a, n);
    s += f634(a, n);
    s += f635(a, n);
    s += f636(a, n);
    s += f637(a, n);
    s += f638(a, n);
    s += f639(a, n);
    s += f640(a, n);
    s += f641(a, n);
    s += f642(a, n);
    s += f643(a, n);
    s += f644(a, n);
    s += f645(a, n);
    s += f646(a, n);
    s += f647(a, n);
    s += f648(a, n);
    s += f649(a, n);
    s += f650(a, n);
    s += f651(a, n);
    s += f652(a, n);
    s += f653(a, n);
    s += f654(a, n);
    s += f655(a, n);
    s += f656(a, n);
    s += f657(a, n);
    s += f658(a, n);
    s += f659(a, n);
    s += f660(a, n);
    s += f661(a, n);
    s += f662(a, n);
    s += f663(a, n);
    s += f664(a, n);
    s += f665(a, n);
    s += f666(a, n);
    s += f667(a, n);
    s += f668(a, n);
    s += f669(a, n);
    s += f670(a, n);
    s += f671(a, n);
    s += f672(a, n);
    s += f673(a, n);
    s += f674(a, n);
    s += f675(a, n);
    s += f676(a, n);
    s += f677(a, n);
    s += f678(a, n);
    s += f679(a, n);
    s += f680(a, n);
    s += f681(a, n);
    s += f682(a, n);
    s += f683(a, n);
    s += f684(a, n);
    s += f685(a, n);
    s += f686(a, n);
    s += f687(a, n);
    s += f688(a, n);
    s += f689(a, n);
    s += f690(a, n);
    s += f691(a, n);
    s += f692(a, n);
    s += f693(a, n);
    s += f694(a, n);
    s += f695(a, n);
    s += f696(a, n);
    s += f697(a, n);
    s += f698(a, n);
    s += f699(a, n);
    s += f700(a, n);
    s += f701(a, n);
    s += f702(a, n);
    s += f703(a, n);
    s += f704(a, n);
    s += f705(a, n);
    s += f706(a, n);
    s += f707(a, n);
    s += f708(a, n);
    s += f709(a, n);
    s += f710(a, n);
    s += f711(a, n);
    s += f712(a, n);
    s += f713(a, n);
    s += f714(a, n);
    s += f715(a, n);
    s += f716(a, n);
    s += f717(a, n);
    s += f718(a, n);
    s += f719(a, n);
    s += f720(a, n);
    s += f721(a, n);
    s += f722(a, n);
    s += f723(a, n);
    s += f724(a, n);
    s += f725(a, n);
    s += f726(a, n);
    s += f727(a, n);
    s += f728(a, n);
    s += f729(a, n);
    s += f730(a, n);
    s += f731(a, n);
    s += f732(a, n);
    s += f733(a, n);
    s += f734(a, n);
    s += f735(a, n);
    s += f736(a, n);
    s += f737(a, n);
    s += f738(a, n);
    s += f739(a, n);
    s += f740(a, n);
    s += f741(a, n);
    s += f742(a, n);
    s += f743(a, n);
    s += f744(a, n);
    s += f745(a, n);
    s += f746(a, n);
    s += f747(a, n);
    s += f748(a, n);
    s += f749(a, n);
    s += f750(a, n);
    s += f751(a, n);
    s += f752(a, n);
    s += f753(a, n);
    s += f754(a, n);
    s += f755(a, n);
    s += f756(a, n);
    s += f757(a, n);
    s += f758(a, n);
    s += f759(a, n);
    s += f760(a, n);
    s += f761(a, n);
    s += f762(a, n);
    s += f763(a, n);
    s += f764(a, n);
    s += f765(a, n);
    s += f766(a, n);
    s += f767(a, n);
    s += f768(a, n);
    s += f769(a, n);
    s += f770(a, n);
    s += f771(a, n);
    s += f772(a, n);
    s += f773(a, n);
    s += f774(a, n);
    s += f775(a, n);
    s += f776(a, n);
    s += f777(a, n);
    s += f778(a, n);
    s += f779(a, n);
    s += f780(a, n);
    s += f781(a, n);
    s += f782(a, n);
    s += f783(a, n);
    s += f784(a, n);
    s += f785(a, n);
    s += f786(a, n);
    s += f787(a, n);
    s += f788(a, n);
    s += f789(a, n);
    s += f790(a, n);
    s += f791(a, n);
    s += f792(a, n);
    s += f793(a, n);
    s += f794(a, n);
    s += f795(a, n);
    s += f796(a, n);
    s += f797(a, n);
    s += f798(a, n);
    s += f799(a, n);
    s += f800(a, n);
    s += f801(a, n);
    s += f802(a, n);
    s += f803(a, n);
    s += f804(a, n);
    s += f805(a, n);
    s += f806(a, n);
    s += f807(a, n);
    s += f808(a, n);
    s += f809(a, n);
    s += f810(a, n);
    s += f811(a, n);
    s += f812(a, n);
    s += f813(a, n);
    s += f814(a, n);
    s += f815(a, n);
    s += f816(a, n);
    s += f817(a, n);
    s += f818(a, n);
    s += f819(a, n);
    s += f820(a, n);
    s += f821(a, n);
    s += f822(a, n);
    s += f823(a, n);
    s += f824(a, n);
    s += f825(a, n);
    s += f826(a, n);
    s += f827(a, n);
    s += f828(a, n);
    s += f829(a, n);
    s += f830(a, n);
    s += f831(a, n);
    s += f832(a, n);
    s += f833(a, n);
    s += f834(a, n);
    s += f835(a, n);
    s += f836(a, n);
    s += f837(a, n);
    s += f838(a, n);
    s += f839(a, n);
    s += f840(a, n);
    s += f841(a, n);
    s += f842(a, n);
    s += f843(a, n);
    s += f844(a, n);
    s += f845(a, n);
    s += f846(a, n);
    s += f847(a, n);
    s += f848(a, n);
    s += f849(a, n);
    s += f850(a, n);
    s += f851(a, n);
    s += f852(a, n);
    s += f853(a, n);
    s += f854(a, n);
    s += f855(a, n);
    s += f856(a, n);
    s += f857(a, n);
    s += f858(a, n);
    s += f859(a, n);
    s += f860(a, n);
    s += f861(a, n);
    s += f862(a, n);
    s += f863(a, n);
    s += f864(a, n);
    s += f865(a, n);
    s += f866(a, n);
    s += f867(a, n);
    s += f868(a, n);
    s += f869(a, n);
    s += f870(a, n);
    s += f871(a, n);
    s += f872(a, n);
    s += f873(a, n);
    s += f874(a, n);
    s += f875(a, n);
    s += f876(a, n);
    s += f877(a, n);
    s += f878(a, n);
    s += f879(a, n);
    s += f880(a, n);
    s += f881(a, n);
    s += f882(a, n);
    s += f883(a, n);
    s += f884(a, n);
    s += f885(a, n);
    s += f886(a, n);
    s += f887(a, n);
    s += f888(a, n);
    s += f889(a, n);
    s += f890(a, n);
    s += f891(a, n);
    s += f892(a, n);
    s += f893(a, n);
    s += f894(a, n);
    s += f895(a, n);
    s += f896(a, n);
    s += f897(a, n);
    s += f898(a, n);
    s += f899(a, n);
    s += f900(a, n);
    s += f901(a, n);
    s += f902(a, n);
    s += f903(a, n);
    s += f904(a, n);
    s += f905(a, n);
    s += f906(a, n);
    s += f907(a, n);
    s += f908(a, n);
    s += f909(a, n);
    s += f910(a, n);
    s += f911(a, n);
    s += f912(a, n);
    s += f913(a, n);
    s += f914(a, n);
    s += f915(a, n);
    s += f916(a, n);
    s += f917(a, n);
    s += f918(a, n);
    s += f919(a, n);
    s += f920(a, n);
    s += f921(a, n);
    s += f922(a, n);
    s += f923(a, n);
    s += f924(a, n);
    s += f925(a, n);
    s += f926(a, n);
    s += f927(a, n);
    s += f928(a, n);
    s += f929(a, n);
    s += f930(a, n);
    s += f931(a, n);
    s += f932(a, n);
    s += f933(a, n);
    s += f934(a, n);
    s += f935(a, n);
    s += f936(a, n);
    s += f937(a, n);
    s += f938(a, n);
    s += f939(a, n);
    s += f940(a, n);
    s += f941(a, n);
    s += f942(a, n);
    s += f943(a, n);
    s += f944(a, n);
    s += f945(a, n);
    s += f946(a, n);
    s += f947(a, n);
    s += f948(a, n);
    s += f949(a, n);
    s += f950(a, n);
    s += f951(a, n);
    s += f952(a, n);
    s += f953(a, n);
    s += f954(a, n);
    s += f955(a, n);
    s += f956(a, n);
    s += f957(a, n);
    s += f958(a, n);
    s += f959(a, n);
    s += f960(a, n);
    s += f961(a, n);
    s += f962(a, n);
    s += f963(a, n);
    s += f964(a, n);
    s += f965(a, n);
    s += f966(a, n);
    s += f967(a, n);
    s += f968(a, n);
    s += f969(a, n);
    s += f970(a, n);
    s += f971(a, n);
    s += f972(a, n);
    s += f973(a, n);
    s += f974(a, n);
    s += f975(a, n);
    s += f976(a, n);
    s += f977(a, n);
    s += f978(a, n);
    s += f979(a, n);
    s += f980(a, n);
    s += f981(a, n);
    s += f982(a, n);
    s += f983(a, n);
    s += f984(a, n);
    s += f985(a, n);
    s += f986(a, n);
    s += f987(a, n);
    s += f988(a, n);
    s += f989(a, n);
    s += f990(a, n);
    s += f991(a, n);
    s += f992(a, n);
    s += f993(a, n);
    s += f994(a, n);
    s += f995(a, n);
    s += f996(a, n);
    s += f997(a, n);
    s += f998(a, n);
    s += f999(a, n);
    return s;
}
