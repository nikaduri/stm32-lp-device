/**
 * @file    battery.c
 * @brief   BatteryGauge: see battery.h for the contract.
 *
 * How the estimate is made
 * ------------------------
 * The gauge keeps one internal level in 1/1000 % (priv.level_m) and shows
 * it rounded. Every reading is first turned into an open-circuit voltage
 * (OCV) estimate:
 *
 *   on battery:  OCV = Vbat + I_load * R_int
 *   charging:    OCV = Vbat - (I_charge - I_load) * R_int
 *
 * and the OCV goes through a LiPo curve table to a percentage.
 *
 * 1. Rested reading at wake-up (OLED and buzzer off, the most trusted).
 *    - Cold boot (nothing saved): the level is the rested estimate.
 *    - On battery: the level only follows it down, and stays at most
 *      CFG_BATT_HYST_DPCT above it (a ratchet: noise can't make it creep
 *      up, and a few noisy wakes can't push it below the truth). If the
 *      rested estimate is CFG_BATT_REJUMP_DPCT or more above the level,
 *      the cell was charged while we were off (USB can't wake the MCU),
 *      so the level jumps to it.
 *    - Charging: only up, capped at 99 %.
 *    - At or below CFG_BATT_EMPTY_MV: empty (level 0), and it stays empty
 *      through the rebound of a rested cell until USB or a real recharge.
 * 2. Readings while awake (about 1 Hz, under load).
 *    - Out-of-range samples (ADC failure) are dropped. A sample far from
 *      the filter is a glitch; three in a row mean a real step.
 *    - An exponential filter (1/8) smooths the compensated OCV.
 *    - On battery: the same down-only ratchet, but never below a floor:
 *      the rested estimate minus CFG_BATT_AWAKE_DPCT minus what the
 *      estimated load can have drained since (x3). So a wrong load
 *      estimate can't drag the trusted rested value down much.
 *      Empty needs the filtered OCV at the cut-off three seconds running.
 *    - Charging: only up, and no faster than the charge current can fill
 *      the cell (x2), so the voltage step at plug-in doesn't jump the %.
 *      Capped at 99 %; 100 % only when the charger reports done.
 * 3. A charger change resets the filter, so the step in voltage at plug or
 *    unplug is taken at once and not treated as a glitch. The level itself
 *    carries over, so the shown % is continuous.
 */
#include "battery.h"
#include "config.h"
#include <string.h>

#define M_PER_PCT        1000U
#define LEVEL_MAX        (100U * M_PER_PCT)
#define CHARGE_CAP       (99U * M_PER_PCT)

#define MV_MIN_PLAUSIBLE 2500U    /* below: ADC or divider failure, ignore */
#define MV_MAX_PLAUSIBLE 4600U
#define GLITCH_MV        150      /* sample this far from the filter is suspect */
#define GLITCH_STREAK    3U       /* ...unless it repeats this often */
#define EMPTY_STREAK     3U
#define FILTER_SHIFT     3        /* EMA weight 1/8 per reading */
#define MAX_DT_MS        60000U   /* readings further apart count as this */
#define CHARGE_SLACK     2U       /* charging may rise at 2x the coulomb rate */
#define DRAIN_SLACK      3U       /* awake floor falls at 3x the coulomb rate */

#define F_KNOWN          0x01U    /* level holds a real value */
#define F_FILTER         0x02U    /* filt_mv4 seeded */
#define F_TIME           0x04U    /* last_ms valid */
#define F_FLOOR          0x08U    /* floor_m valid (rested reading this wake) */

/* LiPo open-circuit voltage curve (about 0.1 C, 25 C), scaled so that the
 * first and last points are the agreed 0 % and 100 %. */
static const struct { uint16_t mv; uint8_t pct; } k_ocv[] =
{
  { CFG_BATT_EMPTY_MV, 0U },
  { 3500U,   2U },
  { 3600U,   5U },
  { 3650U,   8U },
  { 3700U,  14U },
  { 3730U,  22U },
  { 3760U,  32U },
  { 3790U,  42U },
  { 3820U,  52U },
  { 3860U,  61U },
  { 3900U,  69U },
  { 3950U,  76U },
  { 4000U,  82U },
  { 4050U,  88U },
  { 4100U,  94U },
  { CFG_BATT_FULL_MV, 100U },
};
#define OCV_N (sizeof(k_ocv) / sizeof(k_ocv[0]))

/* ------------------------------------------------------------ helpers */

static uint32_t min_u32(uint32_t a, uint32_t b) { return (a < b) ? a : b; }

static uint32_t ocv_to_m(uint32_t mv)
{
  if (mv <= k_ocv[0].mv)         { return 0U; }
  if (mv >= k_ocv[OCV_N - 1U].mv) { return LEVEL_MAX; }
  for (uint32_t i = 1U; i < OCV_N; i++)
  {
    if (mv < k_ocv[i].mv)
    {
      uint32_t mv0 = k_ocv[i - 1U].mv, mv1 = k_ocv[i].mv;
      uint32_t p0 = k_ocv[i - 1U].pct * M_PER_PCT, p1 = k_ocv[i].pct * M_PER_PCT;
      return p0 + ((p1 - p0) * (mv - mv0)) / (mv1 - mv0);
    }
  }
  return LEVEL_MAX;
}

static uint32_t m_to_pct(uint32_t m) { return (m + (M_PER_PCT / 2U)) / M_PER_PCT; }

static bool plausible(uint16_t mv) { return (mv >= MV_MIN_PLAUSIBLE) && (mv <= MV_MAX_PLAUSIBLE); }

/* Terminal voltage -> open-circuit voltage estimate. */
static uint32_t to_ocv(uint16_t mv, uint16_t load_ma, ChargerState chg)
{
  int32_t into_cell_ma = -(int32_t)load_ma;
  if (chg == CHARGER_CHARGING) { into_cell_ma += (int32_t)CFG_BATT_CHARGE_MA; }
  int32_t ocv = (int32_t)mv - (into_cell_ma * (int32_t)CFG_BATT_RINT_MOHM) / 1000;
  return (ocv < 0) ? 0U : (uint32_t)ocv;
}

/* Charge (1/1000 %) that `ma` moves in `dt_ms`, times `slack`. */
static uint32_t coulombs_m(uint32_t ma, uint32_t dt_ms, uint32_t slack)
{
  /* % = mA * h / mAh * 100  ->  m% = mA * ms * 100000 / (mAh * 3600000).
   * ma <= 1000, dt <= MAX_DT_MS, slack <= 3: fits 32 bits (no 64-bit divide on the M0+). */
  uint32_t num = min_u32(ma, 1000U) * min_u32(dt_ms, MAX_DT_MS) * slack;
  return num / (CFG_BATT_CAPACITY_MAH * 36U);
}

static void refresh(BatteryGauge *g)
{
  const uint32_t level = g->priv.level_m;

  if (!(g->priv.flags & F_KNOWN))
  {
    g->percent = 50U;          /* placeholder until a real reading */
    g->state = (g->charger == CHARGER_DONE) ? BATT_FULL
             : (g->charger == CHARGER_CHARGING) ? BATT_CHARGING : BATT_NORMAL;
    return;
  }
  switch (g->charger)
  {
    case CHARGER_DONE:
      g->percent = 100U;
      g->state = BATT_FULL;
      break;
    case CHARGER_CHARGING:
      g->percent = (uint8_t)min_u32(m_to_pct(level), 99U);
      g->state = BATT_CHARGING;
      break;
    default:
      if (level == 0U)
      {
        g->percent = 0U;
        g->state = BATT_EMPTY;
      }
      else
      {
        uint32_t p = m_to_pct(level);
        g->percent = (uint8_t)((p == 0U) ? 1U : p);   /* running never shows 0 % */
        g->state = (g->percent < CFG_BATT_LOW_PCT) ? BATT_LOW : BATT_NORMAL;
      }
      break;
  }
}

/* A new charger state or a new wake: drop the per-wake filter state. */
static void restart(BatteryGauge *g, ChargerState chg)
{
  g->charger = chg;
  g->priv.flags &= (uint8_t)~(F_FILTER | F_TIME | F_FLOOR);
  g->priv.counts = 0U;
}

static void seed(BatteryGauge *g, uint32_t ocv)
{
  g->priv.filt_mv4 = (uint16_t)(min_u32(ocv, 0x3FFFU) * 4U);
  g->priv.flags |= F_FILTER;
}

/* Down-only ratchet on battery: level <= max(floor, est + hysteresis). */
static void ratchet_down(BatteryGauge *g, uint32_t est)
{
  uint32_t cand = est + (CFG_BATT_HYST_DPCT * (M_PER_PCT / 10U));
  if ((g->priv.flags & F_FLOOR) && (cand < g->priv.floor_m)) { cand = g->priv.floor_m; }
  if (cand < g->priv.level_m) { g->priv.level_m = cand; }
}

/* ------------------------------------------------------------ public */

void batt_init(BatteryGauge *g, uint8_t saved)
{
  memset(g, 0, sizeof(*g));
  g->charger = CHARGER_NONE;
  if (saved <= 100U)
  {
    g->priv.level_m = (uint32_t)saved * M_PER_PCT;
    g->priv.flags = F_KNOWN;
  }
  refresh(g);
}

void batt_update_rested(BatteryGauge *g, uint16_t vbat_mv, ChargerState chg)
{
  g->last_mv = vbat_mv;
  restart(g, chg);
  if (plausible(vbat_mv))
  {
    const uint32_t ocv = to_ocv(vbat_mv, 0U, chg);
    const uint32_t est = ocv_to_m(ocv);
    const bool known = (g->priv.flags & F_KNOWN) != 0U;

    seed(g, ocv);
    switch (chg)
    {
      case CHARGER_DONE:
        g->priv.level_m = LEVEL_MAX;
        break;
      case CHARGER_CHARGING:
      {
        uint32_t t = min_u32(est, CHARGE_CAP);
        if (!known || (t > g->priv.level_m)) { g->priv.level_m = t; }
        break;
      }
      default:
        if (ocv <= CFG_BATT_EMPTY_MV)
        {
          g->priv.level_m = 0U;
        }
        else if (!known || (est >= g->priv.level_m + CFG_BATT_REJUMP_DPCT * (M_PER_PCT / 10U)))
        {
          g->priv.level_m = est;          /* cold boot, or charged while off */
        }
        else
        {
          ratchet_down(g, est);
        }
        {
          uint32_t margin = CFG_BATT_AWAKE_DPCT * (M_PER_PCT / 10U);
          g->priv.floor_m = (est > margin) ? (est - margin) : 0U;
          g->priv.flags |= F_FLOOR;
        }
        break;
    }
    g->priv.flags |= F_KNOWN;
  }
  refresh(g);
}

void batt_update_loaded(BatteryGauge *g, uint16_t vbat_mv, uint16_t load_ma,
                        ChargerState chg, uint32_t now_ms)
{
  g->last_mv = vbat_mv;
  if (chg != g->charger) { restart(g, chg); }
  if (!plausible(vbat_mv)) { refresh(g); return; }

  uint32_t ocv = to_ocv(vbat_mv, load_ma, chg);

  if (!(g->priv.flags & F_KNOWN))
  {
    /* no rested reading this boot: start from this one */
    g->priv.level_m = (chg == CHARGER_DONE) ? LEVEL_MAX
                    : (chg == CHARGER_CHARGING) ? min_u32(ocv_to_m(ocv), CHARGE_CAP)
                    : ocv_to_m(ocv);
    g->priv.flags |= F_KNOWN;
  }

  /* filter, with glitch rejection */
  if (!(g->priv.flags & F_FILTER))
  {
    seed(g, ocv);
  }
  else
  {
    int32_t filt = (int32_t)g->priv.filt_mv4;
    int32_t diff = (int32_t)ocv * 4 - filt;
    if ((diff > GLITCH_MV * 4) || (diff < -GLITCH_MV * 4))
    {
      uint8_t glitches = (uint8_t)((g->priv.counts >> 4) + 1U);
      if (glitches < GLITCH_STREAK)
      {
        g->priv.counts = (uint8_t)((g->priv.counts & 0x0FU) | (glitches << 4));
        refresh(g);
        return;
      }
      seed(g, ocv);                  /* a real step */
    }
    else
    {
      g->priv.filt_mv4 = (uint16_t)(filt + diff / (1 << FILTER_SHIFT));
    }
    g->priv.counts &= 0x0FU;
  }

  /* time since the previous reading */
  uint32_t dt = 0U;
  if (g->priv.flags & F_TIME) { dt = min_u32(now_ms - g->priv.last_ms, MAX_DT_MS); }
  g->priv.last_ms = now_ms;
  g->priv.flags |= F_TIME;

  const uint32_t fmv = g->priv.filt_mv4 / 4U;
  const uint32_t est = ocv_to_m(fmv);

  switch (chg)
  {
    case CHARGER_DONE:
      g->priv.level_m = LEVEL_MAX;
      break;
    case CHARGER_CHARGING:
    {
      uint32_t target = min_u32(est, CHARGE_CAP);
      if (target > g->priv.level_m)
      {
        uint32_t step = coulombs_m(CFG_BATT_CHARGE_MA, dt, CHARGE_SLACK);
        g->priv.level_m = min_u32(target, g->priv.level_m + step);
      }
      break;
    }
    default:
    {
      if (g->priv.flags & F_FLOOR)
      {
        uint32_t drained = coulombs_m(load_ma, dt, DRAIN_SLACK);
        g->priv.floor_m = (g->priv.floor_m > drained) ? (g->priv.floor_m - drained) : 0U;
      }
      uint8_t streak = (uint8_t)(g->priv.counts & 0x0FU);
      streak = (fmv <= CFG_BATT_EMPTY_MV) ? (uint8_t)min_u32(streak + 1U, 15U) : 0U;
      g->priv.counts = (uint8_t)((g->priv.counts & 0xF0U) | streak);
      if (streak >= EMPTY_STREAK) { g->priv.level_m = 0U; }
      else if (g->priv.level_m != 0U) { ratchet_down(g, est); }
      break;
    }
  }
  refresh(g);
}

uint8_t   batt_percent(const BatteryGauge *g) { return g->percent; }
BattState batt_state(const BatteryGauge *g)   { return g->state; }
bool      batt_usb(const BatteryGauge *g)     { return g->charger != CHARGER_NONE; }

uint8_t batt_saved(const BatteryGauge *g)
{
  return (g->priv.flags & F_KNOWN) ? g->percent : (uint8_t)BATT_SAVED_UNKNOWN;
}

uint8_t batt_ocv_to_percent(uint16_t mv) { return (uint8_t)m_to_pct(ocv_to_m(mv)); }
