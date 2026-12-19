// Armored Core For Answer - the port's own settings screens: which page is
// showing, and the script's requests. See acfa_port_menu.h.

#include "acfa_port_menu.h"

#include <algorithm>
#include <chrono>

#include <rex/logging.h>

#include "acfa_hooks.h"

#include <rex/cvar.h>

REXCVAR_DECLARE(bool, acfa_log_state);

namespace {

AcfaMenuPage g_pages[kAcfaPageCount];
bool g_pages_made = false;
int g_page = kAcfaPageVideo;
std::vector<AcfaMenuRow> g_rows;

AcfaMenuPage& Page() {
  if (!g_pages_made) {
    g_pages[kAcfaPageVideo] = AcfaVideoPage();
    g_pages[kAcfaPageInput] = AcfaInputPage();
    g_pages[kAcfaPageKeys] = AcfaKeysPage();
    g_pages[kAcfaPageNetwork] = AcfaNetworkPage();
    g_pages_made = true;
  }
  return g_pages[g_page];
}

void Reload() {
  g_rows = Page().rows ? Page().rows() : std::vector<AcfaMenuRow>();
  if (g_rows.size() > size_t(kAcfaMenuRowCount)) g_rows.resize(kAcfaMenuRowCount);
  if (REXCVAR_GET(acfa_log_state)) {  // (for the keyboard tests: the page's rows as they now stand, in one line)
    std::string shown;
    for (const AcfaMenuRow& r : g_rows)
      if (!r.label.empty()) shown += r.label + " = " + (r.value ? r.value() : std::string()) + "; ";
    REXLOG_INFO("[acfa] page '{}' shows: {}", Page().title, shown);
  }
}

void Show(int page, bool fresh) {
  g_page = std::clamp(page, 0, kAcfaPageCount - 1);
  if (fresh && Page().open) Page().open();
  Reload();
  REXLOG_INFO("[acfa] menu: page '{}' {}", Page().title, fresh ? "opened" : "shown again");
}

}  // namespace

std::string AcfaPortMenuRequest(uint32_t request, bool* flag) {
  const uint32_t op = request / 1000, arg = request % 1000;
  *flag = false;
  if (op == kAcfaMenuOpOpen) {
    Show(int(arg), true);
    return Page().title;
  }
  Page();  // (makes the pages if a request arrives before any page was opened)
  const size_t row = arg;
  const bool has_row = row < g_rows.size() && !g_rows[row].label.empty();
  switch (op) {
    case kAcfaMenuOpLabel:
      return has_row ? g_rows[row].label : std::string();
    case kAcfaMenuOpValue:
      return has_row && g_rows[row].value ? g_rows[row].value() : std::string();
    case kAcfaMenuOpHelp: {
      if (Page().help_override) {
        if (std::string text = Page().help_override(); !text.empty()) return text;
      }
      return has_row ? g_rows[row].help : Page().buttons_help;
    }
    case kAcfaMenuOpUsed:
      *flag = has_row;
      return {};
    case kAcfaMenuOpTitle:
      return Page().title;
    case kAcfaMenuOpLeft:
    case kAcfaMenuOpRight: {
      if (!has_row || !g_rows[row].step) return {};
      // A change can make the game stall for a moment (switching window mode
      // most of all). The menu system reads a stall as the direction being
      // held and repeats it, so one press would step the value several times.
      // Ignore further presses until things have settled: about a quarter of
      // a second normally, a full second after anything that rebuilds the
      // window.
      using clock = std::chrono::steady_clock;
      static clock::time_point ignore_until{};
      if (clock::now() >= ignore_until) {
        ignore_until = clock::now() + std::chrono::milliseconds(g_rows[row].slow ? 1000 : 250);
        g_rows[row].step(op == kAcfaMenuOpRight ? 1 : -1);
        Reload();
        // (for the pad tests: what the row is set to now)
        if (REXCVAR_GET(acfa_log_state)) {
          REXLOG_INFO("[acfa] state: page '{}' row {} value {}", Page().title, row,
                      row < g_rows.size() && g_rows[row].value ? g_rows[row].value() : std::string());
        }
      }
      return {};
    }
    case kAcfaMenuOpPress: {
      if (!has_row || !g_rows[row].press) return {};
      const int next = g_rows[row].press();
      if (next >= 0 && next < kAcfaPageCount && next != g_page) {
        Show(next, true);
        *flag = true;
      } else {
        Reload();
      }
      return {};
    }
    case kAcfaMenuOpPoll:
      if (Page().poll && Page().poll()) {
        Reload();
        *flag = true;
      }
      return {};
    case kAcfaMenuOpAction:
      switch (arg) {
        case kAcfaMenuActionOk:
          *flag = Page().ok && Page().ok();
          REXLOG_INFO("[acfa] menu: page '{}': settings kept and saved", Page().title);
          return {};
        case kAcfaMenuActionDefault:
          if (Page().defaults) Page().defaults();
          Reload();
          return {};
        case kAcfaMenuActionRevert:
          if (Page().revert) Page().revert();
          REXLOG_INFO("[acfa] menu: page '{}': left without keeping changes", Page().title);
          return {};
        case kAcfaMenuActionChanged:
          *flag = Page().changed && Page().changed();
          return {};
        case kAcfaMenuActionRestart:
          REXLOG_INFO("[acfa] menu: restart confirmed");
          AcfaRestartNow();
          return {};
        case kAcfaMenuActionLeave:
          if (Page().parent >= 0) {
            Show(Page().parent, false);
            *flag = true;
          }
          return {};
        default:
          return {};
      }
    default:
      return {};
  }
}
