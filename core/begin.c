/* begin.c - the car has started, and CarPlay opens by itself in full view. Off until somebody turns it on.
 *
 * There is no program here that starts with the car, and none is needed: after its own start the unit starts the app again that was open last, with "1:" in front of its last argument (four starts of
 * four in the logs of an XC60 with an IHU 3.2, a minute after the unit's start). That app waits closed on the home screen. So all there is to do is to wait for the iPhone, and to ask for full view.
 * A service in the manifest would start in more cases, but one that crashes makes a unit start again and again. No setting and no file of the unit is touched.
 *
 * It is tried once in each start, only soon after it, and only once the screen has been free of the camera and of calls for a while: one often backs out right after the start. A mark is on the disk from
 * the request until that has gone well for half a minute. If it is there at a start, this start goes without; if that happens a second time in a row, it is turned off.
 * An IHU 3.2 does NOT give full view to an app that is closed on the home screen: requestFullScreenView was passed over in both starts of an XC60 (30 December 2026), and worked as soon as the tile was
 * open. So the unit's app manager is asked to open the app, as SPAppstore (aaayd) and SensusCarPlay (klusekP) do for an app that does not run yet; the page then goes to full view by itself, as after a
 * tap. NOT known: whether it opens one that runs already. The log says it.
 *
 * After view/begin.c of mazzarin's Stormbreaker 0.1.15 (GPL 2, https://github.com/mazzarin/sensus-apps). Written for an IHU 3.2. The call itself is written anew. */
#include "internal.h"

enum { FREE_MS = 5000, COMES_MS = 15000, LATEST_MS = 120000, SETTLE_MS = 30000 };      /* the iPhone is there and the screen is free for so long; full view has to come within; so long after the start of this app it is over; so long it has to go well */
enum { OVER, WAITS, ASKED, SETTLES };
volatile int begin_state;
static int step;
static u32 since, ready;
static wchar_t app_id[32];

static void went_well(void) { keep_mark(L"open-try", 0); keep_mark(L"open-try-2", 0); }

void begin_start(int by_the_unit, const char *id)      /* before the page is there */
{
  if (!has_mark(L"open-with-car")) return;
  begin_state = BEGIN_ON;
  if (has_mark(L"open-try")) {
    if (has_mark(L"open-try-2")) { LOGE("[begin] twice this app or the unit has ended soon after full view was asked for at the start of the car: it is off now"); begin_choose(0); begin_state = BEGIN_STOPPED; return; }
    LOGE("[begin] the last time ended soon after full view was asked for: this start goes without");
    keep_mark(L"open-try-2", 1);
    if (has_mark(L"open-try-2")) keep_mark(L"open-try", 0);
    return;
  }
  if (!by_the_unit || !id || !*id) return;
  for (int i = 0; i < 31 && (app_id[i] = (wchar_t)(BYTE)id[i]); i++) ;
  LOG("[begin] the unit has started this app: CarPlay is to open by itself once the iPhone is there");
  step = WAITS; since = GetTickCount();
}

void begin_choose(int on)                              /* on: from the car's next start */
{
  keep_mark(L"open-with-car", on);
  went_well();
  step = OVER;
  begin_state = on && has_mark(L"open-with-car") ? BEGIN_ON : BEGIN_OFF;
  LOG("[begin] CarPlay with the start of the car: %s", begin_state == BEGIN_ON ? "on, from the next one on" : "off");
}

/* The unit's app manager is asked for this app, as if its tile had been tapped. A thread of its own, as the call hangs if the other side does. The function destroys the text that it gets. */
static DWORD open_thread(void *unused)
{
  static u32 text[16] __attribute__((aligned(8)));
  HANDLE std = dll_load("NStandardLib.dll"), ipi = dll_load("IPILib.dll");
  void *(*make)(void *, const wchar_t *) = dll_function(std, "??0NString@@QAA@PB_W@Z");
  int (*open)(void *, int) = dll_function(ipi, "?RequestActivateQtApplication@IPI_QtArbiter@@SA?AW4IPI_RESULT@@VNString@@H@Z");
  (void)unused;
  if (!make || !open || !ipi_ready(ipi)) { LOGE("[begin] this unit cannot be asked to open an app"); return 0; }
  make(text, app_id);
  int r = open(text, 0);
  LOG("[begin] the unit was asked to open %S: %d (0 is good)", app_id, r);
  return 0;
}

void begin_beat(int place)                             /* five times a second, on the window's thread; place: the unit's word for it, 2: closed, 3: open on the home screen, 4: full view. */
{
  u32 now = GetTickCount();
  if (step == OVER) return;
  if (step == SETTLES) { if (now - since > SETTLE_MS) { went_well(); step = OVER; } return; }
  if (step == ASKED) {
    if (place == 4) LOG("[begin] full view is there, %u ms after it was asked for", now - since);
    else if (now - since > COMES_MS) LOGE("[begin] full view did not come, the place is %d: this start goes without", place);
    else return;
    step = SETTLES; since = now;
    return;
  }
  if (place == 3 || place == 4) { LOG("[begin] somebody has opened this app already"); step = OVER; return; }
  if (now - since > LATEST_MS) { LOG("[begin] too late for this start"); step = OVER; return; }
  if (place != 2 || carplay_link != LINK_PHONE || carplay_size != 2 || !carplay_free) { ready = 0; return; }
  if (!ready) ready = now | 1;
  if ((int)(now - ready) < FREE_MS) return;
  keep_mark(L"open-try", 1);
  if (!has_mark(L"open-try")) { step = OVER; return; }      /* no mark, no try */
  LOG("[begin] the iPhone is there and the screen is free: the unit is asked to open this app, %u ms after the unit's start", now);
  step = ASKED; since = now;
  HANDLE t = thread_start("open", open_thread, 0, 0, 251);
  if (t) CloseHandle(t);
}

void begin_end(void) { if (step > WAITS) went_well(); step = OVER; }      /* the app ends as it should */
