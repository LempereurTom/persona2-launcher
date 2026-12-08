#include "util.h"

#include <windows.h>
#include <tlhelp32.h>
#include <shellapi.h>

#include <chrono>
#include <cstdio>
#include <fstream>
#include <sstream>

namespace p2 {

std::wstring widen(std::string_view s) {
  if (s.empty()) return {};
  int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0);
  std::wstring w(n, L'\0');
  MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), w.data(), n);
  return w;
}

std::string narrow(std::wstring_view w) {
  if (w.empty()) return {};
  int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), nullptr, 0, nullptr, nullptr);
  std::string s(n, '\0');
  WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), s.data(), n, nullptr, nullptr);
  return s;
}

fs::path u8path(std::string_view s) { return fs::path(widen(s)); }
std::string pathstr(const fs::path& p) { return narrow(p.wstring()); }

bool read_file(const fs::path& p, std::string& out) {
  std::ifstream f(p, std::ios::binary);
  if (!f) return false;
  std::ostringstream ss;
  ss << f.rdbuf();
  out = ss.str();
  return true;
}

bool write_file_atomic(const fs::path& p, std::string_view data) {
  std::error_code ec;
  if (p.has_parent_path()) fs::create_directories(p.parent_path(), ec);
  fs::path tmp = p;
  tmp += L".tmp";
  {
    std::ofstream f(tmp, std::ios::binary | std::ios::trunc);
    if (!f) return false;
    f.write(data.data(), (std::streamsize)data.size());
    if (!f) return false;
  }
  fs::rename(tmp, p, ec);
  if (ec) {
    fs::remove(p, ec);
    fs::rename(tmp, p, ec);
  }
  return !ec;
}

std::string trim(std::string_view s) {
  size_t a = 0, b = s.size();
  while (a < b && (unsigned char)s[a] <= ' ') ++a;
  while (b > a && (unsigned char)s[b - 1] <= ' ') --b;
  return std::string(s.substr(a, b - a));
}

std::string lower(std::string_view s) {
  std::string r(s);
  for (auto& c : r)
    if (c >= 'A' && c <= 'Z') c = char(c - 'A' + 'a');
  return r;
}

std::vector<std::string> split(std::string_view s, char sep) {
  std::vector<std::string> out;
  size_t start = 0;
  for (size_t i = 0; i <= s.size(); ++i) {
    if (i == s.size() || s[i] == sep) {
      out.emplace_back(s.substr(start, i - start));
      start = i + 1;
    }
  }
  return out;
}

std::string replace_all(std::string s, std::string_view from, std::string_view to) {
  if (from.empty()) return s;
  size_t pos = 0;
  while ((pos = s.find(from, pos)) != std::string::npos) {
    s.replace(pos, from.size(), to);
    pos += to.size();
  }
  return s;
}

int64_t now_unix() {
  return std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch())
      .count();
}

std::string human_size(uint64_t bytes, bool decimal_comma) {
  char buf[64];
  double v = (double)bytes;
  const char* unit = "o";
  if (v >= 1e9) {
    v /= 1e9;
    unit = "GB";
  } else if (v >= 1e6) {
    v /= 1e6;
    unit = "MB";
  } else if (v >= 1e3) {
    v /= 1e3;
    unit = "KB";
  } else {
    unit = "B";
  }
  snprintf(buf, sizeof buf, "%.2f %s", v, unit);
  std::string s = buf;
  if (decimal_comma) s = replace_all(s, ".", ",");
  return s;
}

std::string human_duration(int64_t seconds) {
  char buf[32];
  snprintf(buf, sizeof buf, "%lld:%02lld", (long long)(seconds / 3600), (long long)((seconds / 60) % 60));
  return buf;
}

std::string getenv_str(const char* name) {
  wchar_t buf[32768];
  DWORD n = GetEnvironmentVariableW(widen(name).c_str(), buf, 32768);
  if (n == 0 || n >= 32768) return {};
  return narrow(std::wstring_view(buf, n));
}

// --- processes ------------------------------------------------------------

static std::wstring quote_arg(const std::wstring& a) {
  if (!a.empty() && a.find_first_of(L" \t\"") == std::wstring::npos) return a;
  std::wstring r = L"\"";
  size_t bs = 0;
  for (wchar_t c : a) {
    if (c == L'\\') {
      ++bs;
    } else if (c == L'"') {
      r.append(bs * 2 + 1, L'\\');
      r += c;
      bs = 0;
    } else {
      r.append(bs, L'\\');
      r += c;
      bs = 0;
    }
  }
  r.append(bs * 2, L'\\');
  r += L'"';
  return r;
}

static std::wstring build_cmdline(const std::vector<std::string>& argv) {
  std::wstring cmd;
  for (size_t i = 0; i < argv.size(); ++i) {
    if (i) cmd += L' ';
    cmd += quote_arg(widen(argv[i]));
  }
  return cmd;
}

static std::vector<wchar_t> build_env(const ProcOptions& opt) {
  std::map<std::wstring, std::wstring, std::less<>> vars;  // case-insensitive enough for our use
  LPWCH block = GetEnvironmentStringsW();
  for (LPWCH p = block; *p; p += wcslen(p) + 1) {
    std::wstring kv = p;
    size_t eq = kv.find(L'=', 1);
    if (eq == std::wstring::npos) continue;
    std::wstring k = kv.substr(0, eq);
    std::wstring ku = k;
    for (auto& c : ku) c = (wchar_t)towupper(c);
    if (ku == L"PATH") k = L"PATH";
    vars[k] = kv.substr(eq + 1);
  }
  FreeEnvironmentStringsW(block);
  for (auto& [k, v] : opt.env) vars[widen(k)] = widen(v);
  if (!opt.path_prepend.empty()) {
    std::wstring pre;
    for (auto& p : opt.path_prepend) pre += widen(p) + L";";
    vars[L"PATH"] = pre + vars[L"PATH"];
  }
  std::vector<wchar_t> env;
  for (auto& [k, v] : vars) {
    env.insert(env.end(), k.begin(), k.end());
    env.push_back(L'=');
    env.insert(env.end(), v.begin(), v.end());
    env.push_back(0);
  }
  env.push_back(0);
  return env;
}

// CreateProcess looks a bare program name up in the launcher's own PATH, not in the child's: look
// in path_prepend (MSYS2) first, so a player without MSYS2 in PATH still gets cmake from it.
static std::vector<std::string> resolve_program(std::vector<std::string> argv, const ProcOptions& opt) {
  if (argv.empty() || argv[0].find_first_of("/\\:") != std::string::npos) return argv;
  std::error_code ec;
  for (auto& d : opt.path_prepend) {
    fs::path c = u8path(d) / u8path(argv[0]);
    if (!c.has_extension()) c += L".exe";
    if (fs::is_regular_file(c, ec)) {
      argv[0] = pathstr(c);
      break;
    }
  }
  return argv;
}

ProcResult run_process(const std::vector<std::string>& argv, const ProcOptions& opt, const LineFn& on_line) {
  ProcResult res;
  SECURITY_ATTRIBUTES sa{sizeof sa, nullptr, TRUE};
  HANDLE rd = nullptr, wr = nullptr;
  if (!CreatePipe(&rd, &wr, &sa, 0)) return res;
  SetHandleInformation(rd, HANDLE_FLAG_INHERIT, 0);
  HANDLE nul = CreateFileW(L"NUL", GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, &sa, OPEN_EXISTING, 0, nullptr);

  STARTUPINFOW si{};
  si.cb = sizeof si;
  si.dwFlags = STARTF_USESTDHANDLES;
  si.hStdInput = nul;
  si.hStdOutput = wr;
  si.hStdError = wr;
  PROCESS_INFORMATION pi{};
  std::wstring cmd = build_cmdline(resolve_program(argv, opt));
  auto env = build_env(opt);
  std::wstring cwd = opt.cwd.wstring();
  BOOL ok = CreateProcessW(nullptr, cmd.data(), nullptr, nullptr, TRUE,
                           CREATE_UNICODE_ENVIRONMENT | (opt.hidden ? CREATE_NO_WINDOW : 0), env.data(),
                           cwd.empty() ? nullptr : cwd.c_str(), &si, &pi);
  CloseHandle(wr);
  CloseHandle(nul);
  if (!ok) {
    CloseHandle(rd);
    if (on_line) on_line("error: cannot start " + (argv.empty() ? std::string() : argv[0]));
    return res;
  }
  res.started = true;
  // A job object, so that cancelling (or leaving) also stops the children: bash -> pacman, ninja -> g++...
  HANDLE job = CreateJobObjectW(nullptr, nullptr);
  if (job) {
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION li{};
    li.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
    SetInformationJobObject(job, JobObjectExtendedLimitInformation, &li, sizeof li);
    if (!AssignProcessToJobObject(job, pi.hProcess)) {
      CloseHandle(job);
      job = nullptr;
    }
  }
  std::string pending;
  char buf[4096];
  for (;;) {
    DWORD avail = 0;
    if (!PeekNamedPipe(rd, nullptr, 0, nullptr, &avail, nullptr)) break;  // closed
    if (avail == 0) {
      if (opt.cancel && *opt.cancel) {
        if (job) TerminateJobObject(job, 1);
        else TerminateProcess(pi.hProcess, 1);
      }
      if (WaitForSingleObject(pi.hProcess, 30) == WAIT_OBJECT_0) {
        // drain what is left
        if (!PeekNamedPipe(rd, nullptr, 0, nullptr, &avail, nullptr) || avail == 0) break;
      }
      continue;
    }
    DWORD got = 0;
    if (!ReadFile(rd, buf, sizeof buf, &got, nullptr) || got == 0) break;
    pending.append(buf, got);
    size_t nl;
    while ((nl = pending.find_first_of("\r\n")) != std::string::npos) {
      std::string line = pending.substr(0, nl);
      pending.erase(0, nl + 1);
      if (!line.empty() && on_line) on_line(line);
    }
  }
  if (!pending.empty() && on_line) on_line(pending);
  WaitForSingleObject(pi.hProcess, INFINITE);
  DWORD code = 0;
  GetExitCodeProcess(pi.hProcess, &code);
  res.exit_code = (int)code;
  if (job) CloseHandle(job);  // KILL_ON_JOB_CLOSE: nothing started by the command outlives it
  CloseHandle(pi.hProcess);
  CloseHandle(pi.hThread);
  CloseHandle(rd);
  return res;
}

Spawned spawn_logged(const std::vector<std::string>& argv, const ProcOptions& opt, const fs::path& log_file) {
  Spawned s;
  SECURITY_ATTRIBUTES sa{sizeof sa, nullptr, TRUE};
  std::error_code ec;
  fs::create_directories(log_file.parent_path(), ec);
  HANDLE log = CreateFileW(log_file.c_str(), GENERIC_WRITE, FILE_SHARE_READ, &sa, CREATE_ALWAYS,
                           FILE_ATTRIBUTE_NORMAL, nullptr);
  HANDLE nul = CreateFileW(L"NUL", GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, &sa, OPEN_EXISTING, 0, nullptr);
  STARTUPINFOW si{};
  si.cb = sizeof si;
  si.dwFlags = STARTF_USESTDHANDLES;
  si.hStdInput = nul;
  si.hStdOutput = log;
  si.hStdError = log;
  PROCESS_INFORMATION pi{};
  std::wstring cmd = build_cmdline(resolve_program(argv, opt));
  auto env = build_env(opt);
  std::wstring cwd = opt.cwd.wstring();
  BOOL ok = CreateProcessW(nullptr, cmd.data(), nullptr, nullptr, TRUE, CREATE_UNICODE_ENVIRONMENT | CREATE_NO_WINDOW,
                           env.data(), cwd.empty() ? nullptr : cwd.c_str(), &si, &pi);
  if (log != INVALID_HANDLE_VALUE) CloseHandle(log);
  CloseHandle(nul);
  if (!ok) return s;
  CloseHandle(pi.hThread);
  s.handle = pi.hProcess;
  s.pid = pi.dwProcessId;
  return s;
}

bool process_running(Spawned& s, int* exit_code) {
  if (!s.handle) return false;
  if (WaitForSingleObject((HANDLE)s.handle, 0) == WAIT_TIMEOUT) return true;
  DWORD code = 0;
  GetExitCodeProcess((HANDLE)s.handle, &code);
  if (exit_code) *exit_code = (int)code;
  return false;
}

void close_spawned(Spawned& s) {
  if (s.handle) CloseHandle((HANDLE)s.handle);
  s = {};
}

void open_in_explorer(const fs::path& p) {
  std::error_code ec;
  fs::create_directories(p, ec);
  ShellExecuteW(nullptr, L"open", p.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
}

void open_url(const std::string& url) {
  if (url.rfind("https://", 0) != 0) return;
  ShellExecuteW(nullptr, L"open", widen(url).c_str(), nullptr, nullptr, SW_SHOWNORMAL);
}

bool same_volume(const fs::path& a, const fs::path& b) {
  return lower(pathstr(a.root_name())) == lower(pathstr(b.root_name()));
}

bool hardlink_or_copy(const fs::path& from, const fs::path& to, std::string* err) {
  std::error_code ec;
  fs::remove(to, ec);
  fs::create_hard_link(from, to, ec);
  if (!ec) return true;
  fs::copy_file(from, to, fs::copy_options::overwrite_existing, ec);
  if (ec && err) *err = ec.message();
  return !ec;
}

bool exe_running(const fs::path& exe) {
  std::wstring want = exe.filename().wstring();
  if (want.empty()) return false;
  HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
  if (snap == INVALID_HANDLE_VALUE) return false;
  PROCESSENTRY32W pe{};
  pe.dwSize = sizeof pe;
  bool found = false;
  for (BOOL ok = Process32FirstW(snap, &pe); ok && !found; ok = Process32NextW(snap, &pe))
    found = _wcsicmp(pe.szExeFile, want.c_str()) == 0;
  CloseHandle(snap);
  return found;
}

}  // namespace p2
