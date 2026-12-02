// SPDX-License-Identifier: MIT
// C interface to DiagnosticSession (recomp_diagnostics/session_c.h).
#include <cstdio>
#include <cstring>
#include <exception>
#include <new>
#include <recomp_diagnostics/session.hpp>
#include <recomp_diagnostics/session_c.h>
#include <string>
#include <system_error>
#include <vector>
#ifdef _WIN32
#include <windows.h>
#else
#include <cstdlib>
#include <unistd.h>
#endif

using recomp::diagnostics::DiagnosticSession;
namespace fs = std::filesystem;

struct RecompDiagSession {
  std::unique_ptr<DiagnosticSession> session;
  std::string failure;            // a C-side failure (an exception)
  mutable std::string error_text; // what recomp_diag_session_error returned
};

namespace {
fs::path from_utf8(const char *s) {
  std::u8string u(reinterpret_cast<const char8_t *>(s));
  return fs::path(u);
}
std::string to_utf8(const fs::path &p) {
  auto u = p.u8string();
  return {reinterpret_cast<const char *>(u.data()), u.size()};
}
bool copy_out(const std::string &s, char *out, std::size_t n) {
  if (!out || !n || s.size() >= n)
    return false;
  std::memcpy(out, s.c_str(), s.size() + 1);
  return true;
}
std::vector<DiagnosticSession::Sidecar>
sidecars(const RecompReplaySidecar *list, std::size_t count) {
  std::vector<DiagnosticSession::Sidecar> out;
  for (std::size_t i = 0; i < count; ++i)
    if (list[i].source && list[i].source[0] && list[i].dest)
      out.push_back({list[i].source, list[i].dest});
  return out;
}
template <class F> auto guard(RecompDiagSession *s, F &&f) -> decltype(f()) {
  try {
    return f();
  } catch (const std::exception &e) {
    s->failure = e.what();
    s->session->stop(e.what());
  } catch (...) {
    s->failure = "diagnostics session failure";
    s->session->stop("diagnostics session failure");
  }
  return decltype(f())();
}
} // namespace

extern "C" {

void recomp_diag_session_streaming_profile(RecompDiagSessionOptions *o, const char *root,
                                           const char *stem) {
  if (!o)
    return;
  auto p = DiagnosticSession::streaming_profile({}, {});
  o->root = root;
  o->stem = stem;
  o->extension = nullptr;
  o->digits = p.digits;
  o->first_segment = p.first_segment;
  o->segment_frames = p.segment_frames;
  o->history_segments = p.history_segments;
  o->queue_bytes = p.queue_bytes;
  o->history_bytes = p.history_bytes;
  o->segment_checkpoint_bytes = p.segment_checkpoint_bytes;
  o->overflow = RECOMP_DIAG_OVERFLOW_STOP;
}

RecompDiagSession *recomp_diag_session_create(const RecompDiagSessionOptions *o) {
  auto *s = new (std::nothrow) RecompDiagSession;
  if (!s)
    return nullptr;
  try {
    DiagnosticSession::Options opt;
    if (o) {
      opt.root = from_utf8(o->root ? o->root : "");
      opt.stem = o->stem ? o->stem : "";
      if (o->extension)
        opt.extension = o->extension;
      opt.digits = o->digits;
      opt.first_segment = o->first_segment;
      opt.segment_frames = o->segment_frames;
      opt.history_segments = o->history_segments;
      opt.queue_bytes = o->queue_bytes;
      opt.history_bytes = o->history_bytes;
      opt.segment_checkpoint_bytes = o->segment_checkpoint_bytes;
      opt.overflow = o->overflow == RECOMP_DIAG_OVERFLOW_STOP
                         ? DiagnosticSession::Overflow::StopRecording
                         : DiagnosticSession::Overflow::RecoverWithCheckpoint;
    }
    s->session = std::make_unique<DiagnosticSession>(std::move(opt));
  } catch (const std::exception &) {
    delete s;
    return nullptr;
  }
  return s;
}

const char *recomp_diag_session_destroy(RecompDiagSession *s) {
  static thread_local std::string last;
  if (!s)
    return nullptr;
  const char *e = nullptr;
  try {
    e = s->session->shutdown();
  } catch (...) {
    e = "diagnostics session shutdown failed";
  }
  if (!e && !s->failure.empty())
    e = s->failure.c_str();
  // A session-level stop (overflow policy, an oversized checkpoint) is not the
  // worker's own error; report it too.
  if (!e && s->session->status() != DiagnosticSession::Status::Ok &&
      s->session->status() != DiagnosticSession::Status::Full)
    e = s->session->error();
  last = e ? e : "";
  delete s;
  return e ? last.c_str() : nullptr;
}

bool recomp_diag_session_begin(RecompDiagSession *s, const char *header,
                               const RecompReplaySidecar *copies, size_t nc,
                               const RecompReplaySidecar *texts, size_t nt) {
  if (!s || !header || (nc && !copies) || (nt && !texts))
    return false;
  return guard(s, [&] {
    std::string h = header;
    return s->session->begin_segment([&](unsigned) { return h; }, sidecars(copies, nc),
                                     sidecars(texts, nt));
  });
}
unsigned recomp_diag_session_next_segment(const RecompDiagSession *s) {
  return s ? s->session->segment() + 1 : 0;
}
bool recomp_diag_session_snapshot(RecompDiagSession *s, const void *d, size_t n, char kind) {
  return s && guard(s, [&] { return s->session->snapshot(d, n, kind); });
}
bool recomp_diag_session_snapshot_raw(RecompDiagSession *s, const void *d, size_t n) {
  return s && guard(s, [&] { return s->session->snapshot_raw(d, n); });
}
bool recomp_diag_session_line(RecompDiagSession *s, const char *text) {
  return s && text && guard(s, [&] { return s->session->line(text); });
}
bool recomp_diag_session_frame(RecompDiagSession *s, uint64_t frame, const RecompReplayPart *parts,
                               unsigned count) {
  if (!s || (count && !parts) || count > recomp::diagnostics::ReplayWriter::kMaxParts)
    return false;
  return guard(s, [&] {
    DiagnosticSession::Part p[recomp::diagnostics::ReplayWriter::kMaxParts];
    for (unsigned i = 0; i < count; ++i)
      p[i] = {parts[i].data, parts[i].size, parts[i].reuse};
    return s->session->frame(frame, p, count);
  });
}
bool recomp_diag_session_end(RecompDiagSession *s) {
  return s && guard(s, [&] { return s->session->end(); });
}
void recomp_diag_session_completed_frame(RecompDiagSession *s) {
  if (s)
    s->session->completed_frame();
}
bool recomp_diag_session_needs_segment(const RecompDiagSession *s, uint64_t epoch, size_t estimate) {
  return s && s->session->needs_segment(epoch, estimate);
}
void recomp_diag_session_accept_epoch(RecompDiagSession *s, uint64_t epoch) {
  if (s)
    s->session->accept_epoch(epoch);
}
bool recomp_diag_session_ready(RecompDiagSession *s) {
  return s && guard(s, [&] { return s->session->ready(); });
}
bool recomp_diag_session_recording(const RecompDiagSession *s) {
  return s && s->failure.empty() && s->session->recording();
}
bool recomp_diag_session_segment_open(const RecompDiagSession *s) {
  return s && s->session->segment_open();
}
unsigned recomp_diag_session_segment(const RecompDiagSession *s) {
  return s ? s->session->segment() : 0;
}
unsigned recomp_diag_session_oldest_segment(const RecompDiagSession *s) {
  return s ? s->session->oldest_segment() : 0;
}
uint64_t recomp_diag_session_gaps(const RecompDiagSession *s) {
  return s ? s->session->gaps() : 0;
}
bool recomp_diag_session_segment_path(const RecompDiagSession *s, char *out, size_t n) {
  try {
    if (!s)
      return false;
    auto path = s->session->segment_path();
#ifdef _WIN32
    for (auto &c : path)
      if (c == '\\')
        c = '/';
#endif
    return copy_out(path, out, n);
  } catch (...) {
    return false;
  }
}
const char *recomp_diag_session_error(const RecompDiagSession *s) {
  if (!s)
    return "no diagnostics session";
  if (!s->failure.empty())
    return s->failure.c_str();
  if (s->session->recording())
    return nullptr;
  s->error_text = s->session->error() ? s->session->error() : "recording stopped";
  return s->error_text.c_str();
}
void recomp_diag_session_stop(RecompDiagSession *s, const char *reason) {
  if (s)
    s->session->stop(reason ? reason : "stopped");
}
bool recomp_diag_session_report(RecompDiagSession *s, const void *state, size_t state_size,
                                const uint32_t *pixels, unsigned w, unsigned h, const char *text,
                                char *out, size_t out_size) {
  if (!s || (state_size && !state))
    return false;
  return guard(s, [&] {
    DiagnosticSession::Bytes bytes;
    if (state_size) {
      auto *b = static_cast<const std::uint8_t *>(state);
      bytes.assign(b, b + state_size);
    }
    auto path = s->session->report(std::move(bytes), pixels, std::size_t(w) * h, w, h,
                                   text ? text : "");
    auto text_path = to_utf8(path);
#ifdef _WIN32
    for (auto &c : text_path)
      if (c == '\\')
        c = '/';
#endif
    return !path.empty() && (!out || copy_out(text_path, out, out_size));
  });
}

bool recomp_diag_prepare_folder(const char *folder, char *out, size_t n) {
  if (!folder || !*folder)
    return false;
  try {
    std::error_code ec;
    auto dir = from_utf8(folder);
    fs::create_directories(dir, ec);
    if (!fs::is_directory(dir, ec))
      return false;
    dir = fs::absolute(dir, ec).lexically_normal();
    if (ec)
      return false;
#ifdef _WIN32
    const unsigned long pid = GetCurrentProcessId();
#else
    const unsigned long pid = (unsigned long)getpid();
#endif
    auto probe = dir / (".recomp-diag-probe-" + std::to_string(pid));
    {
      std::FILE *f = nullptr;
#ifdef _WIN32
      f = _wfopen(probe.c_str(), L"wb");
#else
      f = std::fopen(probe.c_str(), "wb");
#endif
      if (!f)
        return false;
      std::fclose(f);
    }
    fs::remove(probe, ec);
    auto text = to_utf8(dir);
    for (auto &c : text)
      if (c == '\\')
        c = '/';
    while (text.size() > 1 && text.back() == '/' && text[text.size() - 2] != ':')
      text.pop_back();
    return copy_out(text, out, n);
  } catch (...) {
    return false;
  }
}

bool recomp_diag_getenv(const char *name, char *out, size_t n) {
  if (!name || !out || !n)
    return false;
#ifdef _WIN32
  int wn = MultiByteToWideChar(CP_UTF8, 0, name, -1, nullptr, 0);
  if (wn <= 0)
    return false;
  std::wstring wname(std::size_t(wn), L'\0');
  MultiByteToWideChar(CP_UTF8, 0, name, -1, wname.data(), wn);
  DWORD len = GetEnvironmentVariableW(wname.c_str(), nullptr, 0);
  if (len <= 1)
    return false;
  std::wstring value(len, L'\0');
  if (GetEnvironmentVariableW(wname.c_str(), value.data(), len) != len - 1)
    return false;
  int bytes = WideCharToMultiByte(CP_UTF8, 0, value.c_str(), -1, nullptr, 0, nullptr, nullptr);
  if (bytes <= 1 || std::size_t(bytes) > n)
    return false;
  return WideCharToMultiByte(CP_UTF8, 0, value.c_str(), -1, out, int(n), nullptr, nullptr) > 0;
#else
  const char *v = std::getenv(name);
  return v && *v && copy_out(v, out, n);
#endif
}

} // extern "C"
