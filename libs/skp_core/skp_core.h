/*
  ==============================================================================

 BEGIN_JUCE_MODULE_DECLARATION

  ID:                 skp_core
  vendor:             sKryu Studio
  version:            0.1.0
  name:               skplugins shared core
  description:        プラグイン間で使い回す、JUCE に依存する UI 以外の部品 (アナライザーなど)
  dependencies:       juce_dsp
  minimumCppStandard: 20

 END_JUCE_MODULE_DECLARATION

  ==============================================================================
*/

#pragma once

#include <juce_dsp/juce_dsp.h>

#include "analysis/skp_SignalTap.h"
#include "analysis/skp_SpectrumAnalyzer.h"
