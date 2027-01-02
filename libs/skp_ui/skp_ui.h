/*
  ==============================================================================

 BEGIN_JUCE_MODULE_DECLARATION

  ID:                 skp_ui
  vendor:             sKryu Studio
  version:            0.1.0
  name:               skplugins shared UI
  description:        プラグイン間で使い回す UI 部品 (LookAndFeel、描く倍率など)
  dependencies:       juce_gui_basics, juce_audio_processors
  minimumCppStandard: 20

 END_JUCE_MODULE_DECLARATION

  ==============================================================================
*/

#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include "layout/skp_EditorScale.h"
#include "look_and_feel/skp_LookAndFeel.h"
