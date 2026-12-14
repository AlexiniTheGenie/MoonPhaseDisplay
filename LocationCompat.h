// LocationCompat.h - helper for LocationAuto.ino
//
// Newer ESP32 cores can check the server certificate against a built-in list of trusted
// authorities (useBuiltinCACertBundle). Older ones cannot. This picks whichever is available.
//
// It lives in a header on purpose: the Arduino IDE generates function declarations for .ino
// files and cannot handle C++ templates there, but it does not touch headers.
#pragma once

// Chosen when the client has useBuiltinCACertBundle(): attach the bundle, report true.
template <class T>
auto locUseBundle(T &c, int) -> decltype(c.useBuiltinCACertBundle(), bool()) {
  c.useBuiltinCACertBundle();
  return true;
}

// Fallback for cores without it: report false (the caller then uses setInsecure()).
template <class T>
bool locUseBundle(T &, long) {
  return false;
}
