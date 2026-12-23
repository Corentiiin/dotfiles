// Event provider for sketchybar: pushes changes instead of being polled.
//
//   clock_tick      at second 00 of every wall-clock minute
//   battery_change  whenever macOS updates the power source info or Low
//                   Power Mode is switched
//                   (PERCENT=<0-100> CHARGING=<0|1> CHARGED=<0|1> AC=<0|1>
//                   LPM=<0|1>)
//
// It also makes the macOS menu bar transparent while the pointer is over the
// spaces, so it can't take their clicks (see Menu Bar Over The Spaces).
// It also switches spaces on press (see Menu Bar Over The Spaces). SIGUSR2
// tells it the spaces moved (icons added or removed).
//
// SIGUSR1 re-sends the current battery state (used after a reload or wake).
// The helper exits once sketchybar can no longer be reached, and restarts the
// Lua config when it stops responding (see the watchdog below).

#include <CoreFoundation/CoreFoundation.h>
#include <CoreGraphics/CoreGraphics.h>
#include <IOKit/ps/IOPowerSources.h>
#include <IOKit/ps/IOPSKeys.h>
#include <dispatch/dispatch.h>
#include <errno.h>
#include <libproc.h>
#include <notify.h>
#include <signal.h>
#include <spawn.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

extern char **environ;

// Runs argv and returns its exit status (-1 if it could not run). With
// `output`, captures up to size - 1 bytes of its stdout.
static int run(char *const argv[], char *output, size_t size) {
  posix_spawn_file_actions_t actions;
  posix_spawn_file_actions_init(&actions);
  int fds[2] = { -1, -1 };
  if (output) {
    output[0] = '\0';
    if (pipe(fds) != 0) {
      posix_spawn_file_actions_destroy(&actions);
      return -1;
    }
    posix_spawn_file_actions_adddup2(&actions, fds[1], STDOUT_FILENO);
    posix_spawn_file_actions_addclose(&actions, fds[0]);
    posix_spawn_file_actions_addclose(&actions, fds[1]);
  }

  pid_t pid;
  int error = posix_spawnp(&pid, argv[0], &actions, NULL, argv, environ);
  posix_spawn_file_actions_destroy(&actions);

  if (output) {
    close(fds[1]);
    // Read to EOF even past `size`, so the child never blocks on a full pipe
    size_t length = 0;
    char chunk[4096];
    ssize_t n;
    while ((n = read(fds[0], chunk, sizeof(chunk))) != 0) {
      if (n < 0) {
        if (errno == EINTR) continue;
        break;
      }
      size_t take = size - 1 - length < (size_t)n ? size - 1 - length : (size_t)n;
      memcpy(output + length, chunk, take);
      length += take;
    }
    output[length] = '\0';
    close(fds[0]);
  }

  if (error != 0) return -1;
  int status = 0;
  while (waitpid(pid, &status, 0) < 0 && errno == EINTR);
  return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
}

// Timestamped line in the sketchybar error log
static void log_line(const char* message) {
  char stamp[32];
  time_t now = time(NULL);
  strftime(stamp, sizeof(stamp), "%Y-%m-%d %H:%M:%S", localtime(&now));
  fprintf(stderr, "%s bar_events: %s\n", stamp, message);
}

// Returns false when sketchybar could not be reached. A single failure can be
// transient (e.g. during a reload); only give up after several in a row, which
// means sketchybar is gone for good.
static int consecutive_failures = 0;

static bool trigger(char *const argv[]) {
  int status = run(argv, NULL, 0);
  if (status == 0) {
    consecutive_failures = 0;
    return true;
  }

  char message[96];
  snprintf(message, sizeof(message), "'%s %s' failed (status %d)", argv[1], argv[2], status);
  log_line(message);
  if (++consecutive_failures >= 3) exit(0);
  return false;
}

// ── Watchdog ─────────────────────────────────────────────────────────────────
// SbarLua waits for sketchybar on every call, while sketchybar blocks when it
// pushes events to Lua and Lua's queue is full. After a burst both can end up
// waiting on each other and the bar freezes for good. Lua handles clock_tick
// within milliseconds: if the clock misses several minutes in a row, kill the
// Lua config and reload it. The reload starts a new instance of this helper
// and kills this one.
//
// A reload rebuilds the whole bar, so it is the last resort and never runs
// while the system is merely slow:
//  - only with the display on and the screen unlocked (during a DarkWake or
//    behind the lock screen the GUI barely runs and the clock lags behind);
//  - not in the first minutes after a wake, an unlock or this helper's start,
//    when macOS itself is catching up and a reload only adds to the load;
//  - only after WATCHDOG_STRIKES missed minutes in a row.
// So reloads can't chain every minute, which used to bog the Mac down after a
// long sleep.
#define WATCHDOG_DELAY    5   // seconds after the tick before looking
#define WATCHDOG_GRACE  180   // seconds of quiet after a wake, unlock or start
#define WATCHDOG_STRIKES  3

static time_t watchdog_quiet_until = 0;
static int watchdog_strikes = 0;

static void watchdog_quiet(void) {
  watchdog_quiet_until = time(NULL) + WATCHDOG_GRACE;
  watchdog_strikes = 0;
}

// The config started this helper through sbar.exec: sketchybar → lua → sh
// (running as bash) → bar_events. Kill exactly the lua ancestor, never a
// process that merely mentions sketchybarrc on its command line.
static void kill_lua_config(void) {
  pid_t pid = getppid();
  for (int depth = 0; depth < 4 && pid > 1; depth++) {
    struct proc_bsdinfo info;
    if (proc_pidinfo(pid, PROC_PIDTBSDINFO, 0, &info, sizeof(info)) != sizeof(info)) break;
    if (strcmp(info.pbi_comm, "sketchybar") == 0) break;
    if (strcmp(info.pbi_comm, "lua") == 0) kill(pid, SIGKILL);
    pid = info.pbi_ppid;
  }
}

static bool screen_is_locked(void) {
  CFDictionaryRef session = CGSessionCopyCurrentDictionary();
  if (!session) return false;
  CFBooleanRef locked = CFDictionaryGetValue(session, CFSTR("CGSSessionScreenIsLocked"));
  bool result = locked && CFBooleanGetValue(locked);
  CFRelease(session);
  return result;
}

static void check_clock(time_t ticked) {
  // Slept since the tick (the delay doesn't run during sleep): nothing to compare
  if (time(NULL) - ticked > 30 || CGDisplayIsAsleep(CGMainDisplayID()) || screen_is_locked()) {
    watchdog_quiet();
    return;
  }
  if (time(NULL) < watchdog_quiet_until) return;

  char expected[8];
  strftime(expected, sizeof(expected), "%H:%M", localtime(&ticked));

  char output[16384];
  char *const query[] = { "sketchybar", "--query", "calendar", NULL };
  run(query, output, sizeof(output));
  if (strstr(output, expected)) {
    watchdog_strikes = 0;
    return;
  }

  char message[96];
  if (++watchdog_strikes < WATCHDOG_STRIKES) {
    snprintf(message, sizeof(message), "clock missed %s (%d/%d)", expected,
             watchdog_strikes, WATCHDOG_STRIKES);
    log_line(message);
    return;
  }

  snprintf(message, sizeof(message), "clock missed %s, restarting the Lua config", expected);
  log_line(message);
  watchdog_quiet();
  kill_lua_config();
  char *const reload[] = { "sketchybar", "--reload", NULL };
  run(reload, NULL, 0);
}

// ── Clock ────────────────────────────────────────────────────────────────────
static dispatch_source_t clock_timer;

// One-shot timer re-armed every minute against the wall clock, so it never
// drifts and follows sleep, NTP corrections and manual time changes.
// STRICT + 1 ms leeway: the default leeway lets macOS coalesce the timer and
// deliver it more than a second late.
static void schedule_clock_tick(void) {
  struct timespec now;
  clock_gettime(CLOCK_REALTIME, &now);
  int64_t to_next_minute = (60 - now.tv_sec % 60) * NSEC_PER_SEC - now.tv_nsec;
  // Small margin so the tick never lands just before the minute flips
  dispatch_source_set_timer(clock_timer,
                            dispatch_walltime(NULL, to_next_minute + 5 * NSEC_PER_MSEC),
                            DISPATCH_TIME_FOREVER,
                            NSEC_PER_MSEC);
}

static void clock_tick(void) {
  char *const argv[] = { "sketchybar", "--trigger", "clock_tick", NULL };
  time_t ticked = time(NULL);
  // The timer doesn't run during sleep: a tick long after the previous one
  // means the Mac just woke up
  static time_t previous_tick = 0;
  if (previous_tick && ticked - previous_tick > 90) watchdog_quiet();
  previous_tick = ticked;

  if (trigger(argv)) {
    dispatch_after(dispatch_time(DISPATCH_TIME_NOW, WATCHDOG_DELAY * NSEC_PER_SEC),
                   dispatch_get_main_queue(), ^{ check_clock(ticked); });
  }
  schedule_clock_tick();
}

// ── Battery ──────────────────────────────────────────────────────────────────
static int last_percent = -1, last_charging = -1, last_charged = -1, last_ac = -1, last_lpm = -1;

// Low Power Mode is published as the state of a system notification
#define LOW_POWER_NOTIFICATION "com.apple.system.lowpowermode"
static int low_power_token = NOTIFY_TOKEN_INVALID;

static int low_power_mode(void) {
  uint64_t state = 0;
  if (low_power_token == NOTIFY_TOKEN_INVALID) return 0;
  notify_get_state(low_power_token, &state);
  return state != 0;
}

static bool dict_bool(CFDictionaryRef dict, CFStringRef key) {
  CFBooleanRef value = CFDictionaryGetValue(dict, key);
  return value && CFBooleanGetValue(value);
}

static int dict_int(CFDictionaryRef dict, CFStringRef key) {
  int value = 0;
  CFNumberRef number = CFDictionaryGetValue(dict, key);
  if (number) CFNumberGetValue(number, kCFNumberIntType, &value);
  return value;
}

static void send_battery(bool force) {
  CFTypeRef info = IOPSCopyPowerSourcesInfo();
  if (!info) return;
  CFArrayRef sources = IOPSCopyPowerSourcesList(info);

  for (CFIndex i = 0; sources && i < CFArrayGetCount(sources); i++) {
    CFDictionaryRef source = IOPSGetPowerSourceDescription(info, CFArrayGetValueAtIndex(sources, i));
    if (!source) continue;
    CFStringRef type = CFDictionaryGetValue(source, CFSTR(kIOPSTypeKey));
    if (!type || !CFEqual(type, CFSTR(kIOPSInternalBatteryType))) continue;

    int current = dict_int(source, CFSTR(kIOPSCurrentCapacityKey));
    int max = dict_int(source, CFSTR(kIOPSMaxCapacityKey));
    int percent = max > 0 ? (current * 100 + max / 2) / max : 0;
    int charging = dict_bool(source, CFSTR(kIOPSIsChargingKey));
    // Is Charged: full, or held at the charge limit. While charging is only
    // paused (Optimized Charging, charge hold) both flags are 0
    int charged = dict_bool(source, CFSTR(kIOPSIsChargedKey));
    CFStringRef state = CFDictionaryGetValue(source, CFSTR(kIOPSPowerSourceStateKey));
    int ac = state && CFEqual(state, CFSTR(kIOPSACPowerValue));
    int lpm = low_power_mode();

    // The notification also fires for time-remaining updates: skip no-ops
    if (force || percent != last_percent || charging != last_charging || charged != last_charged || ac != last_ac || lpm != last_lpm) {
      char percent_arg[32], charging_arg[16], charged_arg[16], ac_arg[16], lpm_arg[16];
      snprintf(percent_arg, sizeof(percent_arg), "PERCENT=%d", percent);
      snprintf(charging_arg, sizeof(charging_arg), "CHARGING=%d", charging);
      snprintf(charged_arg, sizeof(charged_arg), "CHARGED=%d", charged);
      snprintf(ac_arg, sizeof(ac_arg), "AC=%d", ac);
      snprintf(lpm_arg, sizeof(lpm_arg), "LPM=%d", lpm);
      char *const argv[] = { "sketchybar", "--trigger", "battery_change",
                             percent_arg, charging_arg, charged_arg, ac_arg, lpm_arg, NULL };
      // Only remember what sketchybar actually received, so a failure is retried
      if (trigger(argv)) last_percent = percent, last_charging = charging, last_charged = charged, last_ac = ac, last_lpm = lpm;
    }
    break;
  }

  if (sources) CFRelease(sources);
  CFRelease(info);
}

static void power_sources_changed(void* context) { send_battery(false); }

// ── Menu Bar Over The Spaces ─────────────────────────────────────────────────
// The macOS menu bar is set to hide: it slides down over sketchybar once the
// pointer rests within 3 px of the top edge (~240 ms later), and hides again
// when the pointer leaves it. Pushing the pointer to the top edge is how it is
// called up, anywhere along the bar: from then on it stays fully usable, over
// the spaces too (File, Edit… sit there), until the pointer leaves the bar.
// Reaching the spaces from below without touching the edge is how they are
// clicked: the menu bar is then kept transparent there, which also lets
// clicks through to sketchybar, in case macOS slides it down anyway. It also
// stays while one of its menus is open. Not in a native fullscreen space:
// there the menu bar is the only one.
//
// A press on a space switches to it right away, like the macOS menu bar acts
// on press: sketchybar only reports a click once the button is released, a
// tenth of a second later (its click handler stays, for app icons and right
// clicks, and skips a space that is already focused).
//
// The pointer is followed with a listen-only event tap: sketchybar itself
// stops seeing it once the menu bar covers the bar. Nothing on this path waits
// on another process: the spaces' position is cached and refreshed in the
// background, and yabai runs in the background too.
extern int SLSMainConnectionID(void);
extern CGError SLSSetMenuBarInsetAndAlpha(int cid, double unused1, double unused2, float alpha);
extern CFUUIDRef CGDisplayCreateUUIDFromDisplayID(uint32_t did);
extern uint64_t SLSManagedDisplayGetCurrentSpace(int cid, CFStringRef uuid);
extern int SLSSpaceGetType(int cid, uint64_t sid);

#define BAR_HEIGHT       34 // sketchybar/bar.lua
#define REVEAL_EDGE      4  // macOS slides the menu bar down from y <= 3 (measured)
#define MAX_RECTS        8
#define MAX_SPACES       10 // sketchybar/items/spaces.lua
#define MAX_SEGMENTS     (MAX_SPACES * 2)
#define SPACE_FULLSCREEN 4
#define MAX_DISPLAYS     8
#define SPACES_STALE     60   // s: re-read the spaces' position on entry past this
#define MENU_CHECK_EVERY 0.1  // s: how often to look for an open menu

struct rects {
  CGRect track[MAX_RECTS];          // the whole spaces control, per display
  int track_count;
  CGRect segment[MAX_SEGMENTS];     // one space's capsule (number + icons)
  int segment_space[MAX_SEGMENTS];  // its space index
  int segment_count;
};

static int connection;
static struct rects spaces;        // the spaces track on each display (main queue only)
static bool in_band = false;       // pointer within the bar's height
static bool fullscreen = false;    // the display under the pointer shows a fullscreen app
static bool menubar_clear = false;
static bool menubar_called = false; // the pointer touched the top edge since entering the bar
static dispatch_queue_t query_queue, yabai_queue;
static bool query_running = false, query_again = false;
static CFAbsoluteTime spaces_read = 0;

// Display frames, cached: every mouse move on screen goes through the tap, so
// its usual path (pointer far from the bar) must not ask the WindowServer
// anything. Refreshed when the display setup changes.
static CGRect display_frame[MAX_DISPLAYS];
static CGDirectDisplayID display_id[MAX_DISPLAYS];
static uint32_t display_count = 0;
static double band_bottom = 0; // lowest y any display's bar reaches

static void read_displays(void) {
  if (CGGetActiveDisplayList(MAX_DISPLAYS, display_id, &display_count) != kCGErrorSuccess) display_count = 0;
  band_bottom = 0;
  for (uint32_t i = 0; i < display_count; i++) {
    display_frame[i] = CGDisplayBounds(display_id[i]);
    double bottom = display_frame[i].origin.y + BAR_HEIGHT;
    if (i == 0 || bottom > band_bottom) band_bottom = bottom;
  }
}

static void set_menubar_clear(bool clear) {
  if (clear == menubar_clear) return;
  menubar_clear = clear;
  SLSSetMenuBarInsetAndAlpha(connection, 0, 1, clear ? 0.0f : 1.0f);
}

// `sketchybar --query <item>`: "bounding_rects": { "display-1": { "origin":
// [ x, y ], "size": [ w, h ] }, … } with one rect per display it shows on
static int query_rects(const char *item, CGRect *rects, int max) {
  char output[8192];
  char *const argv[] = { "sketchybar", "--query", (char *)item, NULL };
  if (run(argv, output, sizeof(output)) != 0) return 0;

  int count = 0;
  char *cursor = strstr(output, "\"bounding_rects\"");
  // The rects end where the bracket's members start
  char *end = cursor ? strstr(cursor, "\"bracket\":") : NULL;
  if (end) *end = '\0';
  while (cursor && count < max && (cursor = strstr(cursor, "\"origin\""))) {
    double x, y, w, h;
    char *size = strstr(cursor, "\"size\"");
    if (!size) break;
    if (sscanf(strchr(cursor, '[') + 1, "%lf , %lf", &x, &y) == 2
        && sscanf(strchr(size, '[') + 1, "%lf , %lf", &w, &h) == 2)
      rects[count++] = CGRectMake(x, y, w, h);
    cursor = size;
  }
  return count;
}

// ~3 ms per item, in the background
static struct rects query_spaces(void) {
  struct rects result = { .track_count = 0, .segment_count = 0 };
  result.track_count = query_rects("spaces.track", result.track, MAX_RECTS);
  for (int space = 1; space <= MAX_SPACES && result.track_count > 0; space++) {
    char item[32];
    snprintf(item, sizeof(item), "segment.%d", space);
    CGRect found[MAX_RECTS];
    int n = query_rects(item, found, MAX_RECTS);
    for (int i = 0; i < n && result.segment_count < MAX_SEGMENTS; i++) {
      result.segment[result.segment_count] = found[i];
      result.segment_space[result.segment_count++] = space;
    }
  }
  return result;
}

static void pointer_moved(CGPoint point);

// Main queue. The track grows and shrinks with the app icons: refreshed when
// sketchybar redraws the spaces (SIGUSR2) or the displays change, and on
// entering the bar if it is old (11 sketchybar queries, ~35 ms of work)
static void refresh_spaces(void) {
  if (query_running) { query_again = true; return; }
  query_running = true;
  spaces_read = CFAbsoluteTimeGetCurrent();
  dispatch_async(query_queue, ^{
    struct rects fresh = query_spaces();
    dispatch_async(dispatch_get_main_queue(), ^{
      query_running = false;
      // An empty answer (sketchybar reloading) keeps the last known position
      if (fresh.track_count > 0) spaces = fresh;
      if (query_again) { query_again = false; refresh_spaces(); }
      // Apply right away if the pointer is already in the bar
      CGEventRef now = CGEventCreate(NULL);
      if (now) { pointer_moved(CGEventGetLocation(now)); CFRelease(now); }
    });
  });
}

static bool fullscreen_at(CGDirectDisplayID display) {
  CFUUIDRef uuid = CGDisplayCreateUUIDFromDisplayID(display);
  if (!uuid) return false;
  CFStringRef string = CFUUIDCreateString(NULL, uuid);
  CFRelease(uuid);
  uint64_t space = SLSManagedDisplayGetCurrentSpace(connection, string);
  CFRelease(string);
  return space && SLSSpaceGetType(connection, space) == SPACE_FULLSCREEN;
}

// A menu of the menu bar is open: a window at the pop-up menu level (~1 ms,
// so at most every MENU_CHECK_EVERY while the pointer moves)
static bool menu_open_now(void) {
  CFArrayRef windows = CGWindowListCopyWindowInfo(kCGWindowListOptionOnScreenOnly | kCGWindowListExcludeDesktopElements,
                                                  kCGNullWindowID);
  if (!windows) return false;
  int menu_level = CGWindowLevelForKey(kCGPopUpMenuWindowLevelKey);
  bool open = false;
  for (CFIndex i = 0; i < CFArrayGetCount(windows) && !open; i++) {
    CFNumberRef layer = CFDictionaryGetValue(CFArrayGetValueAtIndex(windows, i), kCGWindowLayer);
    int value = 0;
    if (layer && CFNumberGetValue(layer, kCFNumberIntType, &value)) open = value == menu_level;
  }
  CFRelease(windows);
  return open;
}

static bool menu_open(void) {
  static CFAbsoluteTime checked = 0;
  static bool open = false;
  CFAbsoluteTime now = CFAbsoluteTimeGetCurrent();
  if (now - checked >= MENU_CHECK_EVERY) { open = menu_open_now(); checked = now; }
  return open;
}

// Within the rect's width and above its bottom: the rect starts at the top of
// the bar, and the screen edge above it counts too
static bool in_column(CGRect rect, CGPoint point) {
  return point.x >= rect.origin.x && point.x < rect.origin.x + rect.size.width
         && point.y >= rect.origin.y - BAR_HEIGHT && point.y < rect.origin.y + rect.size.height;
}

static void leave_band(void) {
  in_band = false;
  set_menubar_clear(false);
}

static void pointer_moved(CGPoint point) {
  // Fast path: below every display's bar
  if (point.y >= band_bottom) {
    if (in_band) leave_band();
    return;
  }

  double depth = BAR_HEIGHT;
  CGDirectDisplayID display = 0;
  for (uint32_t i = 0; i < display_count; i++) {
    if (CGRectContainsPoint(display_frame[i], point)) {
      depth = point.y - display_frame[i].origin.y;
      display = display_id[i];
      break;
    }
  }
  if (depth >= BAR_HEIGHT) {
    if (in_band) leave_band();
    return;
  }

  if (!in_band) {
    in_band = true;
    menubar_called = false;
    fullscreen = fullscreen_at(display);
    // Kept up to date by SIGUSR2; only a safety net, the cache is used meanwhile
    if (CFAbsoluteTimeGetCurrent() - spaces_read > SPACES_STALE) refresh_spaces();
  }

  if (depth < REVEAL_EDGE) menubar_called = true;

  bool over = false;
  for (int i = 0; i < spaces.track_count && !over; i++) over = in_column(spaces.track[i], point);
  // Already clear: nothing over the spaces can open a menu of the menu bar
  if (over && !fullscreen && !menubar_called && (menubar_clear || !menu_open())) set_menubar_clear(true);
  else set_menubar_clear(false);
}

static CFMachPortRef pointer_tap;

// Sends `yabai -m <args>` straight to yabai's socket, as its own client does,
// without starting a process: a 4-byte length, then the arguments, each ended
// by a NUL, and a final NUL. Waits for yabai's answer (it closes the socket
// when done). False if yabai couldn't be reached.
static bool yabai_message(const char **args, int count) {
  const char *user = getenv("USER");
  if (!user) return false;
  struct sockaddr_un address = { .sun_family = AF_UNIX };
  snprintf(address.sun_path, sizeof(address.sun_path), "/tmp/yabai_%s.socket", user);

  char message[256];
  int length = 0;
  for (int i = 0; i < count; i++) {
    size_t size = strlen(args[i]) + 1;
    if (sizeof(int) + length + size + 1 > sizeof(message)) return false;
    memcpy(message + sizeof(int) + length, args[i], size);
    length += size;
  }
  message[sizeof(int) + length++] = '\0';
  memcpy(message, &length, sizeof(int));

  int fd = socket(AF_UNIX, SOCK_STREAM, 0);
  if (fd < 0) return false;
  int on = 1;
  setsockopt(fd, SOL_SOCKET, SO_NOSIGPIPE, &on, sizeof(on));
  bool sent = connect(fd, (struct sockaddr *)&address, sizeof(address)) == 0
              && send(fd, message, sizeof(int) + length, 0) == (ssize_t)(sizeof(int) + length);
  if (sent) {
    shutdown(fd, SHUT_WR);
    char reply[256];
    while (read(fd, reply, sizeof(reply)) > 0);
  }
  close(fd);
  return sent;
}

static void displays_changed(CGDirectDisplayID display, CGDisplayChangeSummaryFlags flags, void *context) {
  if (flags & kCGDisplayBeginConfigurationFlag) return;
  read_displays();
  // sketchybar lays the bars out again once the displays settle
  dispatch_after(dispatch_time(DISPATCH_TIME_NOW, 2 * NSEC_PER_SEC), dispatch_get_main_queue(), ^{ refresh_spaces(); });
}

// Left press on a space while the menu bar is out of the way (transparent):
// focus that space now
static void pointer_pressed(CGPoint point) {
  pointer_moved(point);
  if (!menubar_clear) return;
  for (int i = 0; i < spaces.segment_count; i++) {
    if (!in_column(spaces.segment[i], point)) continue;
    int target = spaces.segment_space[i];
    dispatch_async(yabai_queue, ^{
      char space[8];
      snprintf(space, sizeof(space), "%d", target);
      const char *args[] = { "space", "--focus", space };
      // Fails harmlessly on the focused space
      if (!yabai_message(args, 3)) {
        char *const argv[] = { "yabai", "-m", "space", "--focus", space, NULL };
        run(argv, NULL, 0);
      }
    });
    return;
  }
}

static CGEventRef pointer_event(CGEventTapProxy proxy, CGEventType type, CGEventRef event, void *context) {
  if (type == kCGEventTapDisabledByTimeout || type == kCGEventTapDisabledByUserInput) {
    CGEventTapEnable(pointer_tap, true);
  } else if (type == kCGEventLeftMouseDown) {
    pointer_pressed(CGEventGetLocation(event));
  } else {
    pointer_moved(CGEventGetLocation(event));
  }
  return event;
}

static void restore_menubar(void) { SLSSetMenuBarInsetAndAlpha(connection, 0, 1, 1.0f); }

static void watch_pointer(void) {
  connection = SLSMainConnectionID();
  query_queue = dispatch_queue_create("bar_events.spaces", DISPATCH_QUEUE_SERIAL);
  read_displays();
  CGDisplayRegisterReconfigurationCallback(displays_changed, NULL);
  yabai_queue = dispatch_queue_create("bar_events.yabai", DISPATCH_QUEUE_SERIAL);
  // The menu bar back as it should be, whatever a previous instance left, and
  // again whenever this one exits
  restore_menubar();
  atexit(restore_menubar);

  // Button releases too: a click can open or close a menu without a move
  CGEventMask mask = CGEventMaskBit(kCGEventMouseMoved) | CGEventMaskBit(kCGEventLeftMouseDragged)
                   | CGEventMaskBit(kCGEventRightMouseDragged) | CGEventMaskBit(kCGEventLeftMouseDown)
                   | CGEventMaskBit(kCGEventLeftMouseUp)
                   | CGEventMaskBit(kCGEventRightMouseUp);
  pointer_tap = CGEventTapCreate(kCGSessionEventTap, kCGTailAppendEventTap, kCGEventTapOptionListenOnly,
                                 mask, pointer_event, NULL);
  if (!pointer_tap) {
    log_line("no event tap: the menu bar stays over the spaces");
    return;
  }
  CFRunLoopSourceRef source = CFMachPortCreateRunLoopSource(NULL, pointer_tap, 0);
  CFRunLoopAddSource(CFRunLoopGetMain(), source, kCFRunLoopCommonModes);
  CFRelease(source);

  // sketchybar redrew the spaces (new icons): read their position again
  signal(SIGUSR2, SIG_IGN);
  dispatch_source_t moved = dispatch_source_create(DISPATCH_SOURCE_TYPE_SIGNAL, SIGUSR2, 0,
                                                   dispatch_get_main_queue());
  dispatch_source_set_event_handler(moved, ^{ refresh_spaces(); });
  dispatch_resume(moved);
  refresh_spaces();

  // pkill on reload: don't leave the menu bar transparent
  signal(SIGTERM, SIG_IGN);
  dispatch_source_t term = dispatch_source_create(DISPATCH_SOURCE_TYPE_SIGNAL, SIGTERM, 0,
                                                  dispatch_get_main_queue());
  dispatch_source_set_event_handler(term, ^{ exit(0); });
  dispatch_resume(term);
}

int main(void) {
  signal(SIGUSR1, SIG_IGN);
  dispatch_source_t resend = dispatch_source_create(DISPATCH_SOURCE_TYPE_SIGNAL, SIGUSR1, 0,
                                                    dispatch_get_main_queue());
  dispatch_source_set_event_handler(resend, ^{ send_battery(true); });
  dispatch_resume(resend);

  notify_register_dispatch(LOW_POWER_NOTIFICATION, &low_power_token, dispatch_get_main_queue(),
                           ^(int token) { send_battery(false); });

  CFRunLoopSourceRef power = IOPSNotificationCreateRunLoopSource(power_sources_changed, NULL);
  if (power) CFRunLoopAddSource(CFRunLoopGetMain(), power, kCFRunLoopDefaultMode);

  clock_timer = dispatch_source_create(DISPATCH_SOURCE_TYPE_TIMER, 0, DISPATCH_TIMER_STRICT,
                                       dispatch_get_main_queue());
  dispatch_source_set_event_handler(clock_timer, ^{ clock_tick(); });
  schedule_clock_tick();
  dispatch_resume(clock_timer);

  watch_pointer();
  watchdog_quiet();
  send_battery(true);
  CFRunLoopRun();
  return 0;
}
