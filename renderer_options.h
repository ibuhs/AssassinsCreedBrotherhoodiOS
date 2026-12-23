// Metal renderer options Assassin's Creed Brotherhood uses on every host.
#pragma once

#include <cstdlib>
#include <string>

namespace acb {

// Prebuild recorded pipelines in both modes. For unseen effects the default
// waits for an accurate draw. Background compilation may use a stand-in.
// Explicit developer options follow the saved preference.
inline constexpr bool kBackgroundByDefault = false;

inline void ConfigureShaders(bool background = kBackgroundByDefault) {
  std::string options = "--async_shader_compilation=";
  options += background ? "true" : "false";
  // Cached visibility results can hide the vault walls and floor even
  // with a stationary camera. Wait for the current result on both hosts.
  options += " --metal_prebuild_stored_pipelines=true --occlusion_query=strict";
  if (const char* given = std::getenv("REX_METAL_OPTIONS"); given && *given) {
    options += std::string(" ") + given;
  }
  setenv("REX_METAL_OPTIONS", options.c_str(), 1);
}

}  // namespace acb
