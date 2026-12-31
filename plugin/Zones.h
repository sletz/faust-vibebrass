// The controls of a Faust program, by name: "group/label" in a horizontal group, "label" outside.
//
// SPDX-License-Identifier: GPL-3.0-only

#pragma once

#include <stdexcept>
#include <string>
#include <unordered_map>
#include <vector>

#ifndef FAUSTFLOAT
#define FAUSTFLOAT double
#endif
#include "base.h"

namespace vibebrass {

struct Zones : public UI {
  std::unordered_map<std::string, double*> at;
  std::vector<std::string> groups;

  double* find(const std::string& name) const {
    const auto x = at.find(name);
    if (x == at.end()) throw std::runtime_error("the Faust program has no control " + name);
    return x->second;
  }

  void openTabBox(const char*) override { groups.push_back(""); }
  void openHorizontalBox(const char* name) override { groups.push_back(std::string(name) + "/"); }
  void openVerticalBox(const char*) override { groups.push_back(""); }       // the program itself, when it has several groups
  void closeBox() override { groups.pop_back(); }
  void add(const char* n, double* z) { at[(groups.empty() ? "" : groups.back()) + n] = z; }
  void addButton(const char* n, double* z) override { add(n, z); }
  void addCheckButton(const char* n, double* z) override { add(n, z); }
  void addVerticalSlider(const char* n, double* z, double, double, double, double) override { add(n, z); }
  void addHorizontalSlider(const char* n, double* z, double, double, double, double) override { add(n, z); }
  void addNumEntry(const char* n, double* z, double, double, double, double) override { add(n, z); }
  void addHorizontalBargraph(const char*, double*, double, double) override {}
  void addVerticalBargraph(const char*, double*, double, double) override {}
  void addSoundfile(const char*, const char*, Soundfile**) override {}
};

}  // namespace vibebrass
