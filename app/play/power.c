/* SPDX-License-Identifier: MPL-2.0 */
#include "power.h"

/* 리튬이온/리튬폴리머 1셀의 방전 곡선(가벼운 부하, mV). 0 %부터 5 % 간격으로 100 %까지.
 * 끝점은 확인한 값(만충 4.20 V, 실용 최저 3.3 V)이고 가운데는 널리 쓰는 1셀 표다(출처와 한계는 decisions D51). */
static const int16_t PW_MV[21] = {3300, 3610, 3690, 3710, 3730, 3750, 3770, 3790, 3800, 3820, 3840,
                                  3850, 3870, 3910, 3950, 3980, 4020, 4080, 4110, 4150, 4200};

int power_mv(int32_t raw) { return raw > 0 ? (int)((raw * PW_MV_PER_1000 + 500) / 1000) : 0; }

int power_pct(int mv)
{
    int i;
    if (mv <= PW_MV[0])
        return 0;
    if (mv >= PW_MV[20])
        return 100;
    for (i = 1; i < 21 && mv >= PW_MV[i]; i++)
        ;
    return (i - 1) * 5 + ((mv - PW_MV[i - 1]) * 5 + (PW_MV[i] - PW_MV[i - 1]) / 2) / (PW_MV[i] - PW_MV[i - 1]);
}

int power_smooth(int32_t *acc, int mv)
{
    *acc = *acc ? *acc - (*acc >> 3) + mv * 2 : mv * 16;      /* 합 = 평균 x 16 */
    return (int)((*acc + 8) >> 4);
}

int power_show(int shown, int pct)
{
    int q = (pct + PW_STEP / 2) / PW_STEP * PW_STEP;
    if (shown < 0 || pct >= shown + 4 || pct <= shown - 4)
        return q;
    return shown;
}

static void put_pct(char *t, int p)
{
    int n = 0;
    if (p >= 100)
        t[n++] = '1', t[n++] = '0', t[n++] = '0';
    else {
        if (p >= 10)
            t[n++] = (char)('0' + p / 10);
        t[n++] = (char)('0' + p % 10);
    }
    t[n++] = '%';
    t[n] = 0;
}

void power_view(int usb, int chg, int shown, power_view_t *v)
{
    v->icon = chg == 2 ? PW_ICON_BOLT : (usb || chg == 1) ? PW_ICON_PLUG : PW_ICON_NONE;
    v->warn = 0;
    v->text[0] = 0;
    if (shown < 0) {
        if (v->icon == PW_ICON_NONE) {               /* 못 읽었고 전원도 모른다 */
            v->text[0] = '-', v->text[1] = '-', v->text[2] = '%', v->text[3] = 0;
        }
        return;                                      /* 전원만 USB 이고 못 읽었으면 플러그만 */
    }
    put_pct(v->text, shown);
    if (v->icon == PW_ICON_NONE)                     /* 충전 중이거나 USB 전원이면 경고하지 않는다(곧 차오른다) */
        v->warn = (uint8_t)(shown <= PW_LOW ? 2 : shown <= PW_WARN ? 1 : 0);
}

int vol_pct(int32_t pot)
{
    if (pot <= VOL_LO)
        return 0;
    if (pot >= VOL_HI)
        return 100;
    return (int)(((pot - VOL_LO) * 100 + (VOL_HI - VOL_LO) / 2) / (VOL_HI - VOL_LO));
}
