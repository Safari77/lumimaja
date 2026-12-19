/*
 * Copyright (c) 2003-2015 Rony Shapiro <ronys@users.sourceforge.net>.
 * All rights reserved. Use of the code is allowed under the
 * Artistic License 2.0 terms, as specified in the LICENSE file
 * distributed with this code, or available from
 * http://www.opensource.org/licenses/artistic-license-2.0.php
 */

/** \file pwsafeapp.cpp
*
*/

// For compilers that support precompilation, includes "wx/wx.h".
#include "wx/wxprec.h"
#include "wx/cmdline.h"

#ifdef __BORLANDC__
#pragma hdrstop
#endif

#ifndef WX_PRECOMP
#include "wx/wx.h"
#endif

////@begin includes
////@end includes

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <iomanip>
#include <iostream>
#include <mutex>
#include <sodium.h>
#include <string>
#include <string_view>
#include <thread>

#ifdef HAVE_PR_SET_DUMPABLE
#include <sys/prctl.h>
#endif

#ifdef HAVE_PT_DENY_ATTACH
#include <sys/types.h>
#include <sys/ptrace.h>
#endif

using namespace std;

#include "pwsafeapp.h"
#include "passwordsafeframe.h"
#include "version.h"
#include "wxMessages.h"
#include "core/SysInfo.h"
#include "core/PWSprefs.h"
#include "core/PWSrand.h"
#include "core/PWSfileV3.h"
#include "pwsclip.h"
#include <wx/gauge.h>
#include <wx/timer.h>
#include "../../os/dir.h"
#include <wx/tokenzr.h>
#include <wx/fs_arc.h>
#include <wx/bookctrl.h>
#include <wx/propdlg.h>
#include <wx/textfile.h>
#include <wx/snglinst.h>
#include "../../core/PWSLog.h"
#include "./pwsmenushortcuts.h"
#include "HelpDialog.h"
#include "IconProvider.h"
#include "ThemeManager.h"


#include <wx/spinctrl.h>
#include <wx/taskbar.h>

#ifdef __WXMSW__
#include <wx/msw/msvcrt.h>
#endif
#if wxCHECK_VERSION(2,9,2)
#include <wx/richmsgdlg.h>
#endif
////@begin XPM images
////@end XPM images

#if wxCHECK_VERSION(2,9,0)
#define STR(s) s
#else
#define STR(s) wxT(s)
#endif


// wx debug messages (a) don't really interest us, and
// (b) manage to crash wx 3.0.2 under Windows due to some
// odd initialization sequence error, so we just shut them up.
// Need to do this in a global as well, as we die in another
// global trace in Release Windows build

class RestrainLog {
public:
  RestrainLog(wxLogLevel level) {
    wxLog::SetComponentLevel(wxT("wx"), level);
  }
};

static RestrainLog restLog(wxLOG_Info);

static const wxCmdLineEntryDesc cmdLineDesc[] = {
  {wxCMD_LINE_SWITCH, STR("?"), STR("help"),
   STR("displays command line usage"),
   wxCMD_LINE_VAL_NONE, wxCMD_LINE_OPTION_HELP},
  {wxCMD_LINE_SWITCH, STR("V"), STR("version"),
   STR("display version information and exit"),
   wxCMD_LINE_VAL_NONE, wxCMD_LINE_PARAM_OPTIONAL},
  {wxCMD_LINE_SWITCH, STR("r"), STR("read-only"),
   STR("open database read-only"),
   wxCMD_LINE_VAL_NONE, wxCMD_LINE_PARAM_OPTIONAL},
  {wxCMD_LINE_OPTION, STR("v"), STR("validate"),
   STR("validate (and repair) database"),
   wxCMD_LINE_VAL_STRING, wxCMD_LINE_PARAM_OPTIONAL},
  {wxCMD_LINE_SWITCH, STR("c"), STR("close"),
   STR("start 'closed', without prompting for database"),
   wxCMD_LINE_VAL_NONE, wxCMD_LINE_PARAM_OPTIONAL},
  {wxCMD_LINE_SWITCH, STR("s"), STR("silent"),
   STR("start 'silently', minimized and with no database"),
   wxCMD_LINE_VAL_NONE, wxCMD_LINE_PARAM_OPTIONAL},
  {wxCMD_LINE_SWITCH, STR("m"), STR("minimized"),
   STR("like '-c', plus start minimized"),
   wxCMD_LINE_VAL_NONE, wxCMD_LINE_PARAM_OPTIONAL},
  {wxCMD_LINE_OPTION, STR("u"), STR("username"),
   STR("use specified user preferences instead of current user"),
   wxCMD_LINE_VAL_STRING, wxCMD_LINE_PARAM_OPTIONAL},
  {wxCMD_LINE_OPTION, STR("h"), STR("hostname"),
   STR("use specified host preferences instead of current host"),
   wxCMD_LINE_VAL_STRING, wxCMD_LINE_PARAM_OPTIONAL},
  {wxCMD_LINE_OPTION, STR("g"), STR("config_file"),
   STR("use specified configuration file instead of default"),
   wxCMD_LINE_VAL_STRING, wxCMD_LINE_PARAM_OPTIONAL},
  {wxCMD_LINE_PARAM, NULL, NULL, STR("database"),
   wxCMD_LINE_VAL_STRING,
   (wxCMD_LINE_PARAM_OPTIONAL | wxCMD_LINE_PARAM_MULTIPLE)},
  {wxCMD_LINE_NONE, NULL, NULL, NULL, wxCMD_LINE_VAL_NONE, 0}
};

#undef STR

static wxReporter aReporter;
static wxAsker    anAsker;

namespace {

class Argon2ProgressDialog : public wxDialog
{
public:
  Argon2ProgressDialog(wxWindow *parent, const std::atomic<bool> &done)
    : wxDialog(parent, wxID_ANY, _("Lumimaja"), wxDefaultPosition, wxDefaultSize,
               wxCAPTION | wxSTAY_ON_TOP),
      m_done(done),
      m_gauge(nullptr),
      m_timer(this)
  {
    wxBoxSizer *sizer = new wxBoxSizer(wxVERTICAL);
    wxStaticText *label = new wxStaticText(
        this, wxID_ANY, _("Deriving encryption key (Argon2)..."));
    sizer->Add(label, 0, wxALL | wxALIGN_CENTER_HORIZONTAL, 12);

    m_gauge = new wxGauge(this, wxID_ANY, 100, wxDefaultPosition, wxSize(260, -1),
                          wxGA_HORIZONTAL | wxGA_SMOOTH);
    m_gauge->Pulse();
    sizer->Add(m_gauge, 0, wxLEFT | wxRIGHT | wxBOTTOM | wxEXPAND, 12);

    SetSizerAndFit(sizer);
    CentreOnParent();

    Bind(wxEVT_TIMER, &Argon2ProgressDialog::OnTimer, this);
    Bind(wxEVT_CLOSE_WINDOW, &Argon2ProgressDialog::OnClose, this);
    Bind(wxEVT_INIT_DIALOG, &Argon2ProgressDialog::OnInitDialog, this);
    m_timer.Start(50);
  }

  ~Argon2ProgressDialog() override
  {
    m_timer.Stop();
  }

private:
  void OnInitDialog(wxInitDialogEvent &evt)
  {
    evt.Skip();
    if (m_done.load(std::memory_order_acquire) && IsModal()) {
      m_timer.Stop();
      EndModal(wxID_OK);
    }
  }

  void OnTimer(wxTimerEvent & /* evt */)
  {
    if (m_done.load(std::memory_order_acquire)) {
      m_timer.Stop();
      if (IsModal()) {
        EndModal(wxID_OK);
      }
      return;
    }
    if (m_gauge != nullptr) {
      m_gauge->Pulse();
    }
  }

  void OnClose(wxCloseEvent &evt)
  {
    // Argon2 cannot be safely cancelled mid-derivation; keep modal until done.
    if (m_done.load(std::memory_order_acquire)) {
      evt.Skip();
    } else {
      evt.Veto();
    }
  }

  const std::atomic<bool> &m_done;
  wxGauge *m_gauge;
  wxTimer m_timer;
};

int RunArgon2OffUiThread(wxTimer *idleTimer, const std::function<int()> &work)
{
  if (!wxIsMainThread() || wxTheApp == nullptr) {
    return work();
  }

  struct IdleTimerPauseGuard {
    wxTimer *timer;
    int interval;
    bool wasRunning;
    explicit IdleTimerPauseGuard(wxTimer *t)
      : timer(t), interval(0), wasRunning(false)
    {
      if (timer != nullptr && timer->IsRunning()) {
        interval = timer->GetInterval();
        wasRunning = true;
        timer->Stop();
      }
    }
    ~IdleTimerPauseGuard()
    {
      if (wasRunning && timer != nullptr && interval > 0) {
        timer->Start(interval, wxTIMER_CONTINUOUS);
      }
    }
  } pauseIdle(idleTimer);

  std::mutex mtx;
  std::condition_variable cv;
  std::atomic<bool> done{false};
  int result = ARGON2_INCORRECT_PARAMETER;

  std::thread worker([&]() {
    result = work();
    {
      std::scoped_lock<std::mutex> lk(mtx);
      done.store(true, std::memory_order_release);
    }
    cv.notify_one();
  });

  struct ThreadJoinGuard {
    std::thread &t;
    ~ThreadJoinGuard()
    {
      if (t.joinable()) {
        t.join();
      }
    }
  } joinGuard{worker};

  {
    std::unique_lock<std::mutex> lk(mtx);
    if (cv.wait_for(lk, std::chrono::milliseconds(150),
                    [&]() { return done.load(std::memory_order_acquire); })) {
      return result;
    }
  }

  wxWindow *parent = wxWindow::FindFocus();
  if (parent != nullptr) {
    parent = wxGetTopLevelParent(parent);
  }
  if (parent == nullptr) {
    parent = wxTheApp->GetTopWindow();
  }

  Argon2ProgressDialog dlg(parent, done);
  if (!done.load(std::memory_order_acquire)) {
    dlg.ShowModal();
  }
  return result;
}

void PrintVersionBanner()
{
  const std::string appName = pwsafeAppName.utf8_string();
  const std::string version = pwsafeVersionString.utf8_string();
  std::cout << appName << ' ' << version << '\n';
}

void PrintCommandLineUsage(const char *argv0)
{
  std::string_view prog = (argv0 != nullptr && argv0[0] != '\0') ? argv0 : "lumimaja";
  if (const auto slash = prog.rfind('/'); slash != std::string_view::npos) {
    prog.remove_prefix(slash + 1);
  }

  PrintVersionBanner();
  std::cout << "Usage: " << prog << " [options] [database...]\n";

  for (size_t i = 0; cmdLineDesc[i].kind != wxCMD_LINE_NONE; ++i) {
    const auto &entry = cmdLineDesc[i];
    if (entry.kind == wxCMD_LINE_PARAM) {
      continue;
    }

    std::string spec = "  ";
    if (entry.shortName != nullptr && entry.shortName[0] != '\0') {
      spec += '-';
      spec += entry.shortName;
      if (entry.longName != nullptr && entry.longName[0] != '\0') {
        spec += ", ";
      }
    }
    if (entry.longName != nullptr && entry.longName[0] != '\0') {
      spec += "--";
      spec += entry.longName;
    }
    if (entry.kind == wxCMD_LINE_OPTION) {
      spec += "=<str>";
    }

    const char *desc = (entry.description != nullptr) ? entry.description : "";
    std::cout << std::left << std::setw(26) << spec << desc << '\n';
  }
}

bool TakesOptionValue(std::string_view arg)
{
  return arg == "-v" || arg == "--validate" ||
         arg == "-u" || arg == "--username" ||
         arg == "-h" || arg == "--hostname" ||
         arg == "-g" || arg == "--config_file";
}

} // namespace

/*!
 * Application instance implementation
 */

////@begin implement app
wxIMPLEMENT_APP_NO_MAIN( PwsafeApp );
////@end implement app

int main(int argc, char **argv)
{
  // Handle --version and --help before wxEntry initializes GTK+ so both work
  // in headless terminals and return exit status 0.
  for (int i = 1; i < argc; ++i) {
    const std::string_view arg = (argv[i] != nullptr) ? argv[i] : "";
    if (arg == "--") {
      break;
    }
    if (TakesOptionValue(arg)) {
      ++i;
      continue;
    }
    if (arg == "-V" || arg == "--version") {
      PrintVersionBanner();
      return 0;
    }
    if (arg == "-?" || arg == "--help") {
      PrintCommandLineUsage((argc > 0) ? argv[0] : "lumimaja");
      return 0;
    }
  }
  return wxEntry(argc, argv);
}


/*!
 * PwsafeApp type definition
 */

IMPLEMENT_CLASS( PwsafeApp, wxApp )


/*!
 * PwsafeApp event table definition
 */

  BEGIN_EVENT_TABLE( PwsafeApp, wxApp )

////@begin PwsafeApp event table entries
////@end PwsafeApp event table entries
  EVT_TIMER(IDLE_TIMER_ID, PwsafeApp::OnIdleTimer)
  EVT_CUSTOM(wxEVT_GUI_DB_PREFS_CHANGE, wxID_ANY, PwsafeApp::OnDBGUIPrefsChange)
  END_EVENT_TABLE()

/*!
 * Constructor for PwsafeApp
 */

PwsafeApp::PwsafeApp() : m_idleTimer(new wxTimer(this, IDLE_TIMER_ID)),
                         m_frame(0), m_recentDatabases(0),
                         m_locale(nullptr)
{
  Init();
}

/*!
 * Destructor for PwsafeApp
 */
PwsafeApp::~PwsafeApp()
{
  delete m_idleTimer;
  delete m_recentDatabases;

  PWSprefs::DeleteInstance();
  PWSrand::DeleteInstance();
  PWSLog::DeleteLog();
  PWSclipboard::DeleteInstance();

  delete m_locale;
}

/*!
 * Member initialisation
 */

void PwsafeApp::Init()
{
  m_locale = new wxLocale;

////@begin PwsafeApp member initialisation
////@end PwsafeApp member initialisation
}

#ifdef __WXDEBUG__
void PwsafeApp::OnAssertFailure(const wxChar *file, int line, const wxChar *func,
                const wxChar *cond, const wxChar *msg)
{
  if (m_locale)
    wxApp::OnAssertFailure(file, line, func, cond, msg);
  else
      std::wcerr << file << L'(' << line << L"):"
                 << L" assert \"" << cond << L"\" failed in " << (func? func: L"") << L"(): "
                 << (msg? msg: L"") << endl;
}
#endif


/*!
 * Initialisation for PwsafeApp
 */

bool PwsafeApp::OnInit()
{
  // wxFileSystem takes ownership of the handler and deletes it in CleanUpHandlers().
  wxFileSystem::AddHandler(new wxArchiveFSHandler);

  SetAppName(pwsafeAppName); // NOLINT(clang-analyzer-cplusplus.NewDeleteLeaks)
  SetClassName(wxT("lumimaja"));
  m_core.SetApplicationNameAndVersion(tostdstring(pwsafeAppName),
                                      tostdstring(pwsafeVersionString));
  PWSprefs::SetReporter(&aReporter);
  PWScore::SetReporter(&aReporter);
  PWScore::SetAsker(&anAsker);
  PWSfileV3::SetArgon2Runner([this](const std::function<int()> &work) -> int {
    return RunArgon2OffUiThread(m_idleTimer, work);
  });

#if wxUSE_XPM
  wxImage::AddHandler(new wxXPMHandler);
#endif
#if wxUSE_LIBPNG
  wxImage::AddHandler(new wxPNGHandler);
#endif
#if wxUSE_LIBJPEG
  wxImage::AddHandler(new wxJPEGHandler);
#endif
#if wxUSE_GIF
  wxImage::AddHandler(new wxGIFHandler);
#endif
  // Get progname
  wxString progName((argc > 0) ? argv[0] : wxString(wxT("lumimaja")));
  progName = progName.AfterLast(wxChar('/'));
  // Parse command line
  wxCmdLineParser cmdParser(cmdLineDesc, argc, argv);
  cmdParser.SetLogo(pwsafeAppName + wxT(" ") + pwsafeVersionString);
  int res = cmdParser.Parse();
  if (res != 0)
    return false;

  if (sodium_init() != 0) {
    std::wcerr << L"sodium_init failed." << std::endl;
    return false;
  }

#if defined(HAVE_PR_SET_DUMPABLE)
  // prevent ptrace and creation of core dumps
  if (prctl(PR_SET_DUMPABLE, 0) != 0) {
    std::wcerr << L"prctl failed." << std::endl;
    return false;
  }
#endif

#ifdef HAVE_PT_DENY_ATTACH
  if (ptrace(PT_DENY_ATTACH, 0, 0, 0) != 0) {
    std::wcerr << L"ptrace(PT_DENY_ATTACH, ...) failed." << std::endl;
    return false;
  }
#endif

  // Parse command line options:
  wxString filename, user, host, cfg_file;
  bool cmd_ro = cmdParser.Found(wxT("r"));
  // Next variable currently not referenced
  bool cmd_closed = cmdParser.Found(wxT("c"));
  bool cmd_silent = cmdParser.Found(wxT("s"));
  bool cmd_minimized = cmdParser.Found(wxT("m"));
  bool cmd_user = cmdParser.Found(wxT("u"), &user);
  bool cmd_host = cmdParser.Found(wxT("h"), &host);
  bool cmd_cfg = cmdParser.Found(wxT("g"), &cfg_file);
  bool file_in_cmd = false;
  size_t count = cmdParser.GetParamCount();
  if (count == 1) {
    filename = cmdParser.GetParam();
    file_in_cmd = true;
  }
  else if (count > 1) {
    cmdParser.Usage();
    return false;
  }
  // check for mutually exclusive options
  if ((cmd_closed + cmd_silent + cmd_minimized) > 1) {
    cmdParser.Usage();
    return false;
  }

  if (cmd_user)
    SysInfo::GetInstance()->SetEffectiveUser(tostdstring(user));
  if (cmd_host)
    SysInfo::GetInstance()->SetEffectiveHost(tostdstring(host));
  if (cmd_cfg)
    PWSprefs::SetConfigFile(tostdstring(cfg_file));

  m_core.SetReadOnly(cmd_ro);
  // OK to load prefs now
  PWSprefs *prefs = PWSprefs::GetInstance();

  // Initialize appearance (automatic dark/light mode or user override)
  ThemeManager::Initialize();

  // Initialize English locale
  m_locale->Init(wxLANGUAGE_ENGLISH);

  // if filename passed in command line, it takes precedence
  // over that in preference:
  if (filename.empty()) {
    filename =  prefs->GetPref(PWSprefs::CurrentFile).c_str();
  } else {
    recentDatabases().AddFileToHistory(filename);
  }
  m_core.SetCurFile(tostringx(filename));
  m_core.SetApplicationNameAndVersion(tostdstring(progName),
                                      tostdstring(pwsafeVersionString));

  static wxSingleInstanceChecker appInstance;
  if (!prefs->GetPref(PWSprefs::MultipleInstances) &&
        (appInstance.Create(wxT("lumimaja.lck"), towxstring(pws_os::getuserprefsdir())) &&
         appInstance.IsAnotherRunning()))
  {
    wxMessageBox(_("Another instance of Lumimaja is already running"), _("Lumimaja"),
                          wxOK|wxICON_INFORMATION);
    return false;
  }

#if defined(__X__) || defined(__WXGTK__)
  PWSclipboard::GetInstance()->UsePrimarySelection(prefs->GetPref(PWSprefs::UsePrimarySelectionForClipboard));
#endif

  // here if we're the child
  recentDatabases().Load();

  if (cmd_closed || cmd_minimized) {
    m_core.SetCurFile(L"");
  }
  if (cmd_silent) {
    if ( wxTaskBarIcon::IsAvailable() ) {
      // start silent implies use system tray.
      // Note that if UseSystemTray is already true, then lumimaja will try to run silently anyway
      PWSprefs::GetInstance()->SetPref(PWSprefs::UseSystemTray, true);
    }
    else {
      // We don't want to bring up a UI if running silently
      std::wcerr << L"There appears to be no system tray support in your current environment.  "
                     "lumimaja may not work as expected in silent mode." << std::endl;
    }
  }

  m_appIcons = IconProvider::GetAppIconBundle();

  if (!cmd_closed && !cmd_silent && !cmd_minimized) {
    // Get the file, r/w mode and password from user
    // Note that file may be new
    CSafeCombinationEntry* initWindow = new CSafeCombinationEntry(NULL, m_core);
    int returnValue = initWindow->ShowModal();

    initWindow->Destroy();

    if (returnValue != wxID_OK) {
      return false;
    }
    wxASSERT_MSG(!m_frame, wxT("Frame window created unexpectedly"));
    m_frame = new PasswordSafeFrame(NULL, m_core);
    //returnValue = m_frame->Load(initWindow->GetPassword());
    if (returnValue != 0) {
      // XXX
    }
  } else {
    wxASSERT_MSG(!m_frame, wxT("Frame window created unexpectedly"));
    m_frame = new PasswordSafeFrame(NULL, m_core);
  }

  RestoreFrameCoords();
  if (!cmd_silent)
    m_frame->Show();
  if (cmd_minimized)
    m_frame->Iconize();
  else if (cmd_silent) {
    // Hide UI enumerates top-level windows and its children and hide them,
    // so we need to set top windows first and only then call hideUI
    SetTopWindow(m_frame);
    wxSafeYield();
    m_frame->HideUI(false);
    if (file_in_cmd) {
       // set locked status if file was passed from command line
       m_frame->SetTrayStatus(true);
    }
    else {
       m_core.SetCurFile(L"");
       m_frame->SetTrayClosed();
    }
  } else {
    SetTopWindow(m_frame);
  }
  if (PWSprefs::GetInstance()->GetPref(PWSprefs::UseSystemTray))
    m_frame->ShowTrayIcon();
  return true;
}

/*!
 * Initializing the language support means currently
 * to determine the system default language and
 * activate this one for the application.
 */
/*!
 * Cleanup for PwsafeApp
 */

int PwsafeApp::OnExit()
{
  ThemeManager::Shutdown();
  PWSfileV3::SetArgon2Runner(nullptr);
  m_idleTimer->Stop();
  recentDatabases().Save();
  PWSprefs *prefs = PWSprefs::GetInstance();
  if (!m_core.GetCurFile().empty())
    prefs->SetPref(PWSprefs::CurrentFile, m_core.GetCurFile());
  // Save Application related preferences
  prefs->SaveApplicationPreferences();
  // Save shortcuts, if changed
  if (auto *mgr = PWSMenuShortcuts::GetShortcutsManager(); mgr != nullptr)
    mgr->SaveUserShortcuts();

  PWSMenuShortcuts::DestroyShortcutsManager();
////@begin PwsafeApp cleanup
  return wxApp::OnExit();
////@end PwsafeApp cleanup
}

void PwsafeApp::ConfigureIdleTimer()
{
  const PWSprefs *prefs =   PWSprefs::GetInstance();

  bool isRunning = m_idleTimer->IsRunning();
  bool shouldBeRunning = prefs->GetPref(PWSprefs::LockDBOnIdleTimeout);
  int timeOut = shouldBeRunning ? prefs->GetPref(PWSprefs::IdleTimeout) : 0;

  if (!isRunning) {
    if (shouldBeRunning && timeOut != 0) {
      m_idleTimer->Start(timeOut * 60 * 1000, wxTIMER_CONTINUOUS);
    } else {
      // not running, nor should it be - nop
    }
  } else { // running
    if (!shouldBeRunning || timeOut == 0) {
      m_idleTimer->Stop();
    } else if (timeOut != 0) { // Restart
      m_idleTimer->Start(timeOut * 60 * 1000, wxTIMER_CONTINUOUS);
    }
  }
}

void PwsafeApp::OnIdleTimer(wxTimerEvent &evt)
{
  if (evt.GetId() == IDLE_TIMER_ID && PWSprefs::GetInstance()->GetPref(PWSprefs::LockDBOnIdleTimeout)) {
    if (m_frame != NULL && !m_frame->GetCurrentSafe().IsEmpty()) {
      m_frame->HideUI(true);  //true => lock
    }
  }
}

void PwsafeApp::OnDBGUIPrefsChange(wxEvent& evt)
{
  UNREFERENCED_PARAMETER(evt);
  ConfigureIdleTimer();
}

CRecentDBList &PwsafeApp::recentDatabases()
{
  // we create an instance of m_recentDatabases
  // as late as possible in order to make
  // sure that prefs' is set correcly (user, machine, etc.)
  if (m_recentDatabases == NULL)
    m_recentDatabases = new CRecentDBList;
  return *m_recentDatabases;
}

void PwsafeApp::SaveFrameCoords(void)
{
  if (m_frame == nullptr)
    return;
  if (m_frame->IsMaximized()) {
    PWSprefs::GetInstance()->SetPrefRect(-1, -1, -1, -1);
  }
  else if (m_frame->IsIconized() || !m_frame->IsShown()) {
    //if we save coords when minimized/hidden, lumimaja could be hidden or off
    //screen next time it runs
    return;
  }
  else {
    wxRect rc = m_frame->GetScreenRect();
    PWSprefs::GetInstance()->SetPrefRect(rc.GetTop(), rc.GetBottom(), rc.GetLeft(), rc.GetRight());
  }
}

void PwsafeApp::RestoreFrameCoords(void)
{
  if (m_frame == nullptr)
    return;
  long top, bottom, left, right;
  PWSprefs::GetInstance()->GetPrefRect(top, bottom, left, right);
  if (!(left == -1 && top == -1 && right == -1 && bottom == -1)) {
    wxRect rcApp(left, top, right - left, bottom - top);

    int displayWidth, displayHeight;
    ::wxDisplaySize(&displayWidth, &displayHeight);
    wxRect rcDisplay(0, 0, displayWidth, displayHeight);

    if (!rcApp.IsEmpty() && rcDisplay.Contains(rcApp))
      m_frame->SetSize(rcApp);
  }
}

int PwsafeApp::FilterEvent(wxEvent& evt) {
  const wxEventType et = evt.GetEventType();

  // Clear idle flag for lock-on-idle timer
  // We need a whitelist rather than a blacklist because
  // undocumented events are passed through here as well...
  if ((et == wxEVT_COMMAND_BUTTON_CLICKED) ||
      (et == wxEVT_COMMAND_CHECKBOX_CLICKED) ||
      (et == wxEVT_COMMAND_CHOICE_SELECTED) ||
      (et == wxEVT_COMMAND_LISTBOX_SELECTED) ||
      (et == wxEVT_COMMAND_LISTBOX_DOUBLECLICKED) ||
      (et == wxEVT_COMMAND_TEXT_UPDATED) ||
      (et == wxEVT_COMMAND_TEXT_ENTER) ||
      (et == wxEVT_COMMAND_MENU_SELECTED) ||
      (et == wxEVT_COMMAND_SLIDER_UPDATED) ||
      (et == wxEVT_COMMAND_RADIOBOX_SELECTED) ||
      (et == wxEVT_COMMAND_RADIOBUTTON_SELECTED) ||
      (et == wxEVT_COMMAND_SCROLLBAR_UPDATED) ||
      (et == wxEVT_COMMAND_VLBOX_SELECTED) ||
      (et == wxEVT_COMMAND_COMBOBOX_SELECTED) ||
      (et == wxEVT_COMMAND_TOOL_RCLICKED) ||
      (et == wxEVT_COMMAND_TOOL_ENTER) ||
      (et == wxEVT_COMMAND_SPINCTRL_UPDATED) ||
      (et == wxEVT_LEFT_DOWN) ||
      (et == wxEVT_LEFT_UP) ||
      (et == wxEVT_MIDDLE_DOWN) ||
      (et == wxEVT_MIDDLE_UP) ||
      (et == wxEVT_RIGHT_DOWN) ||
      (et == wxEVT_RIGHT_UP) ||
      (et == wxEVT_MOTION) ||
      (et == wxEVT_ENTER_WINDOW) ||
      (et == wxEVT_LEAVE_WINDOW) ||
      (et == wxEVT_LEFT_DCLICK) ||
      (et == wxEVT_MIDDLE_DCLICK) ||
      (et == wxEVT_RIGHT_DCLICK) ||
      (et == wxEVT_SET_FOCUS) ||
      (et == wxEVT_MOUSEWHEEL) ||
      (et == wxEVT_NAVIGATION_KEY) ||
      (et == wxEVT_KEY_DOWN) ||
      (et == wxEVT_KEY_UP) ||
      (et == wxEVT_SCROLL_TOP) ||
      (et == wxEVT_SCROLL_BOTTOM) ||
      (et == wxEVT_SCROLL_LINEUP) ||
      (et == wxEVT_SCROLL_LINEDOWN) ||
      (et == wxEVT_SCROLL_PAGEUP) ||
      (et == wxEVT_SCROLL_PAGEDOWN) ||
      (et == wxEVT_SCROLL_THUMBTRACK) ||
      (et == wxEVT_SCROLL_THUMBRELEASE) ||
      (et == wxEVT_SCROLL_CHANGED) ||
      (et == wxEVT_SIZE) ||
      (et == wxEVT_MOVE) ||
      (et == wxEVT_ACTIVATE_APP) ||
      (et == wxEVT_ACTIVATE) ||
      (et == wxEVT_SHOW) ||
      (et == wxEVT_ICONIZE) ||
      (et == wxEVT_MAXIMIZE) ||
      (et == wxEVT_MENU_OPEN) ||
      (et == wxEVT_MENU_CLOSE) ||
      (et == wxEVT_MENU_HIGHLIGHT) ||
      (et == wxEVT_CONTEXT_MENU) ||
      (et == wxEVT_JOY_BUTTON_DOWN) ||
      (et == wxEVT_JOY_BUTTON_UP) ||
      (et == wxEVT_JOY_MOVE) ||
      (et == wxEVT_JOY_ZMOVE) ||
      (et == wxEVT_DROP_FILES) ||
      (et == wxEVT_COMMAND_TEXT_COPY) ||
      (et == wxEVT_COMMAND_TEXT_CUT) ||
      (et == wxEVT_COMMAND_TEXT_PASTE) ||
      (et == wxEVT_COMMAND_LEFT_CLICK) ||
      (et == wxEVT_COMMAND_LEFT_DCLICK) ||
      (et == wxEVT_COMMAND_RIGHT_CLICK) ||
      (et == wxEVT_COMMAND_RIGHT_DCLICK) ||
      (et == wxEVT_COMMAND_ENTER) ||
      (et == wxEVT_HELP) ||
      (et == wxEVT_DETAILED_HELP)) {
    RestartIdleTimer();
  }
  if (evt.IsCommandEvent() && evt.GetId() == wxID_HELP &&
      (et == wxEVT_COMMAND_BUTTON_CLICKED ||
       et == wxEVT_COMMAND_MENU_SELECTED)) {
    OnHelp(*wxDynamicCast(&evt, wxCommandEvent));
    return int(true);
  }
  return wxApp::FilterEvent(evt);
}

std::vector<PwsafeApp::CliOptionInfo> PwsafeApp::GetCommandLineHelp()
{
  std::vector<CliOptionInfo> result;
  for (size_t i = 0; cmdLineDesc[i].kind != wxCMD_LINE_NONE; ++i) {
    CliOptionInfo info;
    if (cmdLineDesc[i].shortName != nullptr) {
      info.shortOpt = wxString(cmdLineDesc[i].shortName);
    }
    if (cmdLineDesc[i].longName != nullptr) {
      info.longOpt = wxString(cmdLineDesc[i].longName);
    }
    if (cmdLineDesc[i].description != nullptr) {
      info.description = wxString(cmdLineDesc[i].description);
    }
    result.push_back(std::move(info));
  }
  return result;
}

void PwsafeApp::OnHelp(wxCommandEvent& evt)
{
  wxWindow* win = wxDynamicCast(evt.GetEventObject(), wxWindow);
  wxWindow* topWin = (win != nullptr) ? wxGetTopLevelParent(win) : GetTopWindow();
  if (topWin == nullptr) {
    topWin = GetTopWindow();
  }

  HelpDialog::Section section = HelpDialog::Section::Overview;
  if (topWin != nullptr) {
    const wxString cls = topWin->GetClassInfo()->GetClassName();
    if (auto* propSheet = dynamic_cast<wxPropertySheetDialog*>(topWin); propSheet != nullptr) {
      wxBookCtrlBase* book = propSheet->GetBookCtrl();
      const int pageIdx = (book != nullptr) ? book->GetSelection() : wxNOT_FOUND;
      const wxString pageName = (book != nullptr && pageIdx != wxNOT_FOUND)
                                    ? book->GetPageText(static_cast<size_t>(pageIdx))
                                    : wxString();
      if (cls == wxT("COptions")) {
        if (pageName == _("Backups")) {
          section = HelpDialog::Section::ImportExport;
        } else if (pageName == _("Display")) {
          section = HelpDialog::Section::Appearance;
        } else if (pageName == _("Misc.")) {
          section = HelpDialog::Section::Autotype;
        } else if (pageName == _("Password Policy") || pageName == _("Password History")) {
          section = HelpDialog::Section::Entries;
        } else if (pageName == _("Security")) {
          section = HelpDialog::Section::Security;
        } else if (pageName == _("Shortcuts")) {
          section = HelpDialog::Section::Shortcuts;
        }
      } else if (cls == wxT("AddEditPropSheet")) {
        section = HelpDialog::Section::Entries;
      }
    } else if (cls == wxT("CSafeCombinationEntry") || cls == wxT("CSafeCombinationPrompt") ||
               cls == wxT("CSafeCombinationSetup") || cls == wxT("CSafeCombinationChange") ||
               cls == wxT("CYubiCfgDlg")) {
      section = HelpDialog::Section::Security;
    } else if (cls == wxT("CManagePasswordPolicies") || cls == wxT("CPasswordPolicy") ||
               cls == wxT("PassphraseGenDlg") || cls == wxT("CreateShortcutDlg") ||
               cls == wxT("EditShortcutDlg")) {
      section = HelpDialog::Section::Entries;
    } else if (cls == wxT("CImportTextDlg") || cls == wxT("CImportXMLDlg") ||
               cls == wxT("CExportTextWarningDlgBase") || cls == wxT("MergeDlg")) {
      section = HelpDialog::Section::ImportExport;
    }
  }

  HelpDialog::Show(topWin, section);
}

/**
 * Restart timer using the same notification interval
*/
void PwsafeApp::RestartIdleTimer()
{
  if (m_idleTimer->IsRunning()) {
    int interval = m_idleTimer->GetInterval();
    m_idleTimer->Stop();
    m_idleTimer->Start(interval, wxTIMER_CONTINUOUS);
  }
}
