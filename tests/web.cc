// Makes one web request as a game does, and says what came of it. Run by tests/web.py.
// usage: xenia-pogue-web-test on|off VERB http|https SERVER PORT PATH [redirects=N] [policy=N] [timeout=MS] [header=TEXT]
//                             [body=TEXT] [more=TEXT] [abort=MS]
#include <chrono>
#include <cstdio>
#include <string>
#include <thread>
#include <vector>

#include "xenia/base/cvar.h"
#include "xenia/kernel/xam/xhttp_host.h"

DECLARE_bool(internet);

namespace xhttp = xe::kernel::xam::xhttp;

namespace {

std::span<const uint8_t> Bytes(const std::string& text) { return {reinterpret_cast<const uint8_t*>(text.data()), text.size()}; }

int Failed(const char* what, uint32_t error) {
  std::printf("%s %u\n", what, error);
  std::fflush(stdout);
  return 0;
}

}  // namespace

int main(int count, char** args) {
  if (count < 7) {
    return 2;
  }
  cvars::internet = std::string(args[1]) == "on";
  xhttp::RequestOptions options;
  options.receive_timeout_ms = 5000;
  std::string headers, body, more;
  int abort_after = -1;
  for (int i = 7; i < count; ++i) {
    const std::string arg = args[i];
    const std::string name = arg.substr(0, arg.find('=')), value = arg.substr(arg.find('=') + 1);
    if (name == "redirects") {
      options.max_redirects = std::stoul(value);
    } else if (name == "policy") {
      options.redirect_policy = std::stoul(value);
    } else if (name == "timeout") {
      options.receive_timeout_ms = std::stoul(value);
    } else if (name == "header") {
      headers += value + "\r\n";
    } else if (name == "body") {
      body = value;
    } else if (name == "more") {
      more = value;
    } else if (name == "abort") {
      abort_after = std::stoi(value);
    } else {
      return 2;
    }
  }
  uint32_t error = 0;
  auto session = xhttp::OpenSession({"a game", ""}, &error);
  auto connection =
      xhttp::Connect(session, args[4], uint16_t(std::stoul(args[5])), std::string(args[3]) == "https", &error);
  auto request = xhttp::OpenRequest(connection, {args[2], args[6], "", "", {}}, &error);
  std::jthread aborts;
  if (abort_after >= 0) {
    aborts = std::jthread([&] {
      std::this_thread::sleep_for(std::chrono::milliseconds(abort_after));
      request->Abort();
    });
  }
  if ((error = request->Send(options, headers, Bytes(body), uint32_t(body.size() + more.size())))) {
    return Failed("send", error);
  }
  if (!more.empty() && (error = request->Write(Bytes(more)))) {
    return Failed("write", error);
  }
  error = request->ReceiveResponse();
  for (const std::string& url : request->TakeRedirects()) {
    std::printf("to %s\n", url.c_str());
  }
  if (error) {
    return Failed("response", error);
  }
  const std::string head = request->response_headers();
  std::printf("%s\n", head.substr(0, head.find('\r')).c_str());
  std::string all;
  std::vector<uint8_t> part(7);
  for (uint32_t got = 0;;) {
    if ((error = request->Read(part, &got))) {
      return Failed("read", error);
    }
    if (!got) {
      break;
    }
    all.append(part.begin(), part.begin() + got);
  }
  std::printf("%s", all.c_str());
  return 0;
}
