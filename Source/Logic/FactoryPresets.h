#pragma once
#include <JuceHeader.h>

namespace FactoryPresets
{
    struct PresetItem
    {
        juce::String name;
        juce::String category;
        const char* xmlText;
    };
}

#include "Presets/PresetData_Arp.h"
#include "Presets/PresetData_Bass.h"
#include "Presets/PresetData_Brass.h"
#include "Presets/PresetData_Color.h"
#include "Presets/PresetData_Growl.h"
#include "Presets/PresetData_FX.h"
#include "Presets/PresetData_Leads.h"
#include "Presets/PresetData_Mallets.h"
#include "Presets/PresetData_Organ.h"
#include "Presets/PresetData_Pads.h"
#include "Presets/PresetData_Percussion.h"
#include "Presets/PresetData_Plucks.h"
#include "Presets/PresetData_Keys.h"
#include "Presets/PresetData_Stab.h"
#include "Presets/PresetData_Wobble.h"

namespace FactoryPresets
{
    static inline juce::Array<PresetItem> getPresets()
    {
        juce::Array<PresetItem> list;
        list.ensureStorageAllocated(300);
        addArpPresets(list);
        addBassPresets(list);
        addBrassPresets(list);
        addColorPresets(list);
        addGrowlPresets(list);
        addFXPresets(list);
        addLeadsPresets(list);
        addMalletsPresets(list);
        addOrganPresets(list);
        addPadsPresets(list);
        addPercussionPresets(list);
        addPlucksPresets(list);
        addKeysPresets(list);
        addStabPresets(list);
        addWobblePresets(list);
        return list;
    }
}
