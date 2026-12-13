// mister: the field lock (the MBAACC port's, mbaacc-decomp port/mister/mister_fieldlock.h and mister_front.c's
//   fieldwatch_main / fieldlock_step, f88cdaa76, carried over; here from th07 8e5283c: built for the ARM Linux build only).
//
// Why: with vsync off (TH06_SWAP=0, the MiSTer default) the Pinedra core shows, at each field's take, the last frame it
//   has finished (pinedra doc/CORE.md "Framebuffers on screen"; the display word at control block 0x2008 counts the
//   fields of the screen the core's "VSync follows" names and the framebuffer each took). The game's frame timer ran
//   at 60.000 Hz, free of the CRT's 59.94 Hz fields: its swaps drifted through the field, so a frame showed twice and
//   the next was never shown each time a swap (plus the core's time for it) crossed a take, and once more every
//   ~17 s from the rates' difference.
// The lock: a thread watches the field count and keeps the takes' time and period (FieldModel); after each present
//   the next frame's time is set a little longer or shorter (at most 150 us, under 1%) so that the swap comes at a
//   fixed place before a take (TH06_FIELDLOCK_MS, default below). The game's logic still steps once a frame: it runs
//   at the field rate (59.94 frames a second on the CRT path, as the original on a 59.94 Hz display with vsync).
// TH06_FIELDLOCK=0: off (the 60 Hz timer as before).
#include "FieldLock.hpp"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include <SDL2/SDL_timer.h>

#if defined(__arm__) && defined(__linux__)
#include <fcntl.h>
#include <mutex>
#include <pthread.h>
#include <sys/mman.h>
#include <sys/resource.h>
#include <sys/syscall.h>
#include <thread>
#include <time.h>
#include <unistd.h>
#endif

namespace FieldLock
{
#if defined(__arm__) && defined(__linux__)
// the swap this long before a take: shorter than any frame the core draws after a swap (about 1 ms at the least: a
//   frame that clears sweeps every tile; the lock holds the swap within about 0.5 ms of its place), so every frame is
//   finished after that take and shown by the next one, never by that one. Measured on the board (tateHitch): at
//   3 ms the light frames the core draws in 2 to 3.5 ms finished right at the take, some before it and some after,
//   each change a field shown twice and a frame never shown (turned stage 6: 19 of them, most turned frames were that
//   light; normal: 1); at 0.5 ms none can. The frame is shown 0.5 ms + a field after its swap (was 3 ms + a field)
static const double kBeforeUs = 500.0;
static const double kGain = 0.05;        // of the swap's distance from its place taken back each frame
static const double kStepUs = 150.0;     // at most this much of a frame's time, either way
static const double kStaleUs = 1000000.0; // a model not brought up to date for this long is not used
static const unsigned kGood = 8;          // takes seen before the model is used
static const double kLateUs = 600.0;      // a take seen this long after its time: the watcher was kept waiting
static const unsigned kLateRun = 8;       // so many in a row: the model is wrong, not the watcher late

struct FieldModel
{
    double takeUs = 0;   // a take's time (CLOCK_MONOTONIC microseconds), the last seen or reckoned
    double periodUs = 0; // from one take to the next
    unsigned seen = 0;   // takes seen that fitted since it began; 0: none
    unsigned late = 0;   // takes in a row seen later than the model has them
};

// a take seen at t, n fields after the last one seen (fieldmodel_see)
static void See(FieldModel *m, double t, unsigned n, double nominalUs)
{
    if (!m->seen || !n)
    {
        m->takeUs = t;
        if (!(m->periodUs > 0))
        {
            m->periodUs = nominalUs;
        }
        m->seen = 1;
        m->late = 0;
        return;
    }
    double at = m->takeUs + n * m->periodUs, r = t - at;
    if (r < -3000.0 || (r > kLateUs && m->late + 1 >= kLateRun))
    {
        m->takeUs = t;
        m->periodUs = nominalUs;
        m->seen = 1;
        m->late = 0;
        return;
    }
    if (r > kLateUs)
    {
        m->takeUs = at;
        m->late++;
        return;
    }
    m->late = 0;
    m->takeUs = at + 0.2 * r;
    m->periodUs += 0.02 * r / n;
    if (m->seen < 1000000)
    {
        m->seen++;
    }
}

static std::mutex s_Mutex;
static FieldModel s_Model; // the watcher's last
static bool s_Have;        // s_Model is usable
static bool s_Started;

static double NowUs()
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return t.tv_sec * 1e6 + t.tv_nsec / 1e3;
}

static void Nap(unsigned us)
{
    struct timespec d = {0, (long)us * 1000};
    nanosleep(&d, NULL);
}

static void Publish(const FieldModel *m)
{
    std::lock_guard<std::mutex> lock(s_Mutex);
    s_Have = m != NULL;
    if (m != NULL)
    {
        s_Model = *m;
    }
}

// waits for the field count to leave *count, looking every 150 us, at most limitUs: true, the time and the new count
static bool Edge(const volatile uint32_t *word, uint32_t *count, unsigned limitUs, double *t)
{
    double t0 = NowUs();
    for (;;)
    {
        Nap(150);
        uint32_t c = *word & 0xFFFF;
        double now = NowUs();
        if (c != *count)
        {
            *count = c;
            *t = now;
            return true;
        }
        if (now - t0 > limitUs)
        {
            return false;
        }
    }
}

static void Watch()
{
    setpriority(PRIO_PROCESS, (id_t)syscall(SYS_gettid), -10);
    int fd = open("/dev/mem", O_RDONLY | O_SYNC);
    volatile uint32_t *c =
        fd < 0 ? (volatile uint32_t *)MAP_FAILED
               : (volatile uint32_t *)mmap(NULL, 0x3000, PROT_READ, MAP_SHARED, fd, 0x31000000u);
    if (c == (volatile uint32_t *)MAP_FAILED || c[0x10 / 4] != 0x52444E50u)
    {
        std::fprintf(stderr, "th06: field lock: the Pinedra core's display word cannot be read: not held\n");
        return;
    }
    const volatile uint32_t *word = c + 0x2008 / 4;
    for (;;)
    {
        FieldModel m;
        uint32_t seen = *word & 0xFFFF, was = 0;
        double t1, t2;
        Publish(NULL);
        // two takes some fields apart: the period to start from (47 to 63 fields a second)
        if (!Edge(word, &seen, 60000, &t1))
        {
            Nap(500000);
            continue;
        }
        was = seen;
        Nap(120000);
        seen = *word & 0xFFFF;
        if (!Edge(word, &seen, 60000, &t2))
        {
            Nap(500000);
            continue;
        }
        double nominal = (t2 - t1) / (double)((seen - was) & 0xFFFF);
        if (nominal < 15800.0 || nominal > 21300.0)
        {
            Nap(500000);
            continue;
        }
        See(&m, t2, 0, nominal);
        for (;;)
        {
            // to 1.2 ms before the fourth take from the last one seen, then the next take seen
            double at = m.takeUs + 4 * m.periodUs - 1200.0;
            struct timespec due;
            due.tv_sec = (time_t)(at / 1e6);
            due.tv_nsec = (long)std::fmod(at, 1e6) * 1000;
            while (clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &due, NULL) == EINTR)
            {
            }
            uint32_t now = *word & 0xFFFF;
            unsigned had = m.seen;
            double t;
            if (!Edge(word, &now, 30000, &t))
            {
                break;
            }
            See(&m, t, (now - seen) & 0xFFFF, nominal);
            seen = now;
            if (m.seen < had) // not where the model had it: another rate, from the start
            {
                break;
            }
            Publish(&m);
        }
    }
}

// only with vsync off (TH06_SWAP=0, the start script's default): with vsync on the swap itself waits for the field
static bool Enabled()
{
    const char *swap = std::getenv("TH06_SWAP");
    if (swap == NULL || swap[0] != '0')
    {
        return false;
    }
    const char *e = std::getenv("TH06_FIELDLOCK");
    return !(e != NULL && e[0] == '0');
}

void Start()
{
    if (s_Started || !Enabled())
    {
        return;
    }
    s_Started = true;
    std::thread(Watch).detach();
}

double NextFrameSeconds()
{
    static double before = -1;
    static bool held = false;
    if (!s_Started)
    {
        return 1.0 / 60.0;
    }
    if (before < 0)
    {
        const char *e = std::getenv("TH06_FIELDLOCK_MS");
        before = e != NULL && *e ? std::atof(e) * 1000.0 : kBeforeUs;
    }
    FieldModel m;
    bool have;
    {
        std::lock_guard<std::mutex> lock(s_Mutex);
        have = s_Have;
        m = s_Model;
    }
    // the model's clock (SDL's performance counter may be CLOCK_MONOTONIC_RAW, which drifts from it)
    const double t = NowUs();
    if (!have || m.seen < kGood || t - m.takeUs > kStaleUs)
    {
        if (held)
        {
            held = false;
            std::fprintf(stderr, "th06: field lock: let go (no model of the fields)\n");
        }
        return 1.0 / 60.0;
    }
    if (!held)
    {
        held = true;
        std::fprintf(stderr, "th06: field lock: swaps held %.1f ms before the screen's take (a field %.4f ms)\n",
                     before / 1000.0, m.periodUs / 1000.0);
    }
    const double p = m.periodUs;
    double e = std::fmod(t - m.takeUs + before, p);
    if (e < 0)
    {
        e += p;
    }
    if (e > p / 2)
    {
        e -= p;
    }
    double corr = kGain * e;
    corr = corr > kStepUs ? kStepUs : corr < -kStepUs ? -kStepUs : corr;
    return (p - corr) / 1e6;
}
#else
void Start()
{
}

double NextFrameSeconds()
{
    return 1.0 / 60.0;
}
#endif
} // namespace FieldLock
