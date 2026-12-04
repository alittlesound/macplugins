#define PLUG_NAME "Meloddity"
#define PLUG_MFR "alittlesound"
#define PLUG_VERSION_HEX 0x00010000
#define PLUG_VERSION_STR "1.0.0"
#define PLUG_UNIQUE_ID 'MlOd'
#define PLUG_MFR_ID 'Alts'
#define PLUG_URL_STR "https://github.com/alittlesound/audioplugins"
#define PLUG_EMAIL_STR ""
#define PLUG_COPYRIGHT_STR "Copyright 2026 alittlesound. MIT licence."
#define PLUG_CLASS_NAME Meloddity

#define BUNDLE_NAME "Meloddity"
#define BUNDLE_MFR "alittlesound"
#define BUNDLE_DOMAIN "com"

// A MIDI effect (AU type aumi: Logic's MIDI FX slot) that still declares a silent stereo output, as Oddstep and
// OddArp do. Hosts handle MIDI-only plug-ins badly: Live won't open a VST3 without an audio output, and Logic on
// Apple silicon (which runs MIDI FX out of process) has trouble with MIDI FX that have no audio bus.
// The output is always silent.
#define PLUG_CHANNEL_IO "0-2"

#define PLUG_LATENCY 0
#define PLUG_TYPE 2
#define PLUG_DOES_MIDI_IN 1
#define PLUG_DOES_MIDI_OUT 1
#define PLUG_DOES_MPE 0
#define PLUG_DOES_STATE_CHUNKS 1
#define PLUG_HAS_UI 1
// The layout's size; the window is this times the scale (Theme.h). At "100%" (0.75): 1200 x 972.
#define PLUG_WIDTH 1600
#define PLUG_HEIGHT 1296
#define PLUG_FPS 30
#define PLUG_SHARED_RESOURCES 0
#define PLUG_HOST_RESIZE 0

#define SHARED_RESOURCES_SUBPATH "Meloddity"

#define AUV2_ENTRY Meloddity_Entry
#define AUV2_ENTRY_STR "Meloddity_Entry"
#define AUV2_FACTORY Meloddity_Factory
#define AUV2_VIEW_CLASS Meloddity_View
#define AUV2_VIEW_CLASS_STR "Meloddity_View"

#define AAX_TYPE_IDS 'MlOd'
#define AAX_PLUG_MFR_STR "alittlesound"
#define AAX_PLUG_NAME_STR "Meloddity\nMlOd"
#define AAX_DOES_AUDIOSUITE 0
#define AAX_PLUG_CATEGORY_STR "Effect"
#define VST3_SUBCATEGORY "Instrument|Generator"
#define CLAP_MANUAL_URL "https://github.com/alittlesound/audioplugins"
#define CLAP_SUPPORT_URL "https://github.com/alittlesound/audioplugins/issues"
#define CLAP_DESCRIPTION "Stochastic melody and rhythm generator: note faders, dice, ties, rests, harmony and LFOs"
#define CLAP_FEATURES "note-effect", "utility"

#define APP_NUM_CHANNELS 2
#define APP_N_VECTOR_WAIT 0
#define APP_MULT 1
#define APP_COPY_AUV3 0
#define APP_SIGNAL_VECTOR_SIZE 64

#define ROBOTO_FN "Roboto-Regular.ttf"

#define FONT_REGULAR_FN "TitilliumWeb-Regular.ttf"
#define FONT_SEMIBOLD_FN "TitilliumWeb-SemiBold.ttf"
#define FONT_BOLD_FN "TitilliumWeb-Bold.ttf"
