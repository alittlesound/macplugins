// Hosts the installed Meloddity Audio Unit like Logic does with a MIDI FX: instantiate, initialize, open its
// Cocoa editor at 100% (1200 x 972), click LFO 1's On button, then play eight seconds of transport at 120 BPM
// and check that notes come out (channel 1, in the default range C2-C4), that they stop when the transport
// stops, that Rest at 100% silences it, and that a second instance given the first one's saved state plays
// exactly the same notes (the dice are saved with the project). Then opens it out of process, as Logic on Apple
// silicon hosts MIDI FX, and checks its editor draws. Saves pictures of the editor.
// Usage: au_gui_test before.png after.png out-of-process.png
// SPDX-License-Identifier: MIT
#import <Cocoa/Cocoa.h>
#import <AudioToolbox/AudioToolbox.h>
#import <AudioUnit/AUCocoaUIView.h>
#import <CoreAudioKit/CoreAudioKit.h>
#include <cmath>
#include <cstdio>
#include <vector>

static const int kViewH = 972;
static const AudioUnitParameterID kParamRest = 21;   // the order of EParams in src/Meloddity.h
static const AudioUnitParameterID kParamLength = 34;

static void pump(double sec) { [[NSRunLoop currentRunLoop] runUntilDate:[NSDate dateWithTimeIntervalSinceNow:sec]]; }

// counts dark green (buttons that are on) and light (cream) pixels
static bool Capture(NSWindow* w, NSView* v, const char* path, long* green, long* light) {
  NSBitmapImageRep* rep = nil;
  char cmd[512];
  snprintf(cmd, sizeof cmd, "screencapture -x -o -l %ld /tmp/meloddity_editor_cap.png", (long)[w windowNumber]);
  NSData* data = system(cmd) == 0 ? [NSData dataWithContentsOfFile:@"/tmp/meloddity_editor_cap.png"] : nil;
  if (data) rep = [NSBitmapImageRep imageRepWithData:data];
  if (!rep) {
    rep = [v bitmapImageRepForCachingDisplayInRect:v.bounds];
    [v cacheDisplayInRect:v.bounds toBitmapImageRep:rep];
    printf("capture: cacheDisplayInRect\n");
  }
  *green = *light = 0;
  for (NSInteger y = 0; y < rep.pixelsHigh; y += 4)
    for (NSInteger x = 0; x < rep.pixelsWide; x += 4) {
      NSColor* c = [[rep colorAtX:x y:y] colorUsingColorSpace:[NSColorSpace sRGBColorSpace]];
      if (!c) continue;
      if (c.greenComponent < 0.3 && c.greenComponent > c.redComponent + 0.06 && c.greenComponent > c.blueComponent + 0.04) (*green)++;
      if (c.redComponent + c.greenComponent + c.blueComponent > 2.4) (*light)++;
    }
  if (path) {
    NSData* png = [rep representationUsingType:NSBitmapImageFileTypePNG properties:@{}];
    [png writeToFile:[NSString stringWithUTF8String:path] atomically:YES];
    printf("saved %s (%ld x %ld)\n", path, (long)rep.pixelsWide, (long)rep.pixelsHigh);
  }
  return true;
}

// ---- a host: transport and MIDI output (one per instance)
struct Host {
  double sampleTime = 0, tempo = 120, rate = 44100;
  bool playing = true;
  int ons = 0, offs = 0, wrong = 0;
  std::vector<int> notes;   // note numbers of the note-ons, in order
};

static OSStatus BeatAndTempo(void* h, Float64* beat, Float64* tempo) {
  Host* H = (Host*)h;
  if (beat) *beat = H->sampleTime / H->rate * H->tempo / 60.0;
  if (tempo) *tempo = H->tempo;
  return noErr;
}
static OSStatus Transport2(void* h, Boolean* playing, Boolean* recording, Boolean* changed, Float64* sampleInTimeline,
                           Boolean* cycling, Float64* cycleStart, Float64* cycleEnd) {
  Host* H = (Host*)h;
  if (playing) *playing = H->playing;
  if (recording) *recording = false;
  if (changed) *changed = false;
  if (sampleInTimeline) *sampleInTimeline = H->sampleTime;
  if (cycling) *cycling = false;
  if (cycleStart) *cycleStart = 0;
  if (cycleEnd) *cycleEnd = 0;
  return noErr;
}
static OSStatus Transport1(void* h, Boolean* playing, Boolean* changed, Float64* sampleInTimeline, Boolean* cycling,
                           Float64* cycleStart, Float64* cycleEnd) {
  return Transport2(h, playing, nullptr, changed, sampleInTimeline, cycling, cycleStart, cycleEnd);
}
static OSStatus MusicalTime(void*, UInt32* deltaNext, Float32* num, UInt32* den, Float64* downBeat) {
  if (deltaNext) *deltaNext = 0;
  if (num) *num = 4;
  if (den) *den = 4;
  if (downBeat) *downBeat = 0;
  return noErr;
}
static OSStatus MidiOut(void* h, const AudioTimeStamp*, UInt32, const MIDIPacketList* list) {
  Host* H = (Host*)h;
  const MIDIPacket* p = &list->packet[0];
  for (UInt32 i = 0; i < list->numPackets; i++) {
    for (UInt16 k = 0; k + 2 < p->length; k += 3) {
      const Byte s = p->data[k] & 0xF0;
      if (s == 0x90 && p->data[k + 2] > 0) {
        H->ons++; H->notes.push_back(p->data[k + 1]);
        if (p->data[k + 1] < 48 || p->data[k + 1] > 72 || (p->data[k] & 15) != 0) H->wrong++;
      }
      else if (s == 0x80 || (s == 0x90 && p->data[k + 2] == 0)) H->offs++;
    }
    p = MIDIPacketNext(p);
  }
  return noErr;
}

static AudioUnit Open(Host& H) {
  AudioComponentDescription d = { kAudioUnitType_MIDIProcessor, 'MlOd', 'Alts', 0, 0 };
  AudioComponent c = AudioComponentFindNext(nullptr, &d);
  if (!c) { printf("FAIL: the AU (aumi MlOd Alts) was not found\n"); return nullptr; }
  AudioUnit au = nullptr;
  if (AudioComponentInstanceNew(c, &au)) { printf("FAIL: no instance\n"); return nullptr; }
  UInt32 maxFrames = 512; AudioUnitSetProperty(au, kAudioUnitProperty_MaximumFramesPerSlice, kAudioUnitScope_Global, 0, &maxFrames, sizeof maxFrames);
  HostCallbackInfo hc = {};
  hc.hostUserData = &H;
  hc.beatAndTempoProc = BeatAndTempo;
  hc.musicalTimeLocationProc = MusicalTime;
  hc.transportStateProc = Transport1;     // iPlug2 reads this one; Logic provides both
  hc.transportStateProc2 = Transport2;
  AudioUnitSetProperty(au, kAudioUnitProperty_HostCallbacks, kAudioUnitScope_Global, 0, &hc, sizeof hc);
  AUMIDIOutputCallbackStruct mo = { MidiOut, &H };
  if (AudioUnitSetProperty(au, kAudioUnitProperty_MIDIOutputCallback, kAudioUnitScope_Global, 0, &mo, sizeof mo)) { printf("FAIL: no MIDI output callback\n"); return nullptr; }
  if (AudioUnitInitialize(au)) { printf("FAIL: initialize\n"); return nullptr; }
  return au;
}

static bool Render(AudioUnit au, Host& H, int blocks) {
  static float L[512], R[512];
  struct { AudioBufferList list; AudioBuffer second; } abl;
  AudioTimeStamp ts = {}; ts.mFlags = kAudioTimeStampSampleTimeValid;
  for (int i = 0; i < blocks; i++) {
    abl.list.mNumberBuffers = 2;
    abl.list.mBuffers[0] = { 1, sizeof L, L }; abl.second = { 1, sizeof R, R };
    AudioUnitRenderActionFlags fl = 0;
    ts.mSampleTime = H.sampleTime;
    const OSStatus r = AudioUnitRender(au, &fl, &ts, 0, 512, &abl.list);
    if (r) { printf("FAIL: render %d\n", (int)r); return false; }
    H.sampleTime += 512;
  }
  return true;
}

static void Click(NSWindow* w, NSView* v, float lx, float ly) {
  NSView* target = v;
  while (target.subviews.count) target = target.subviews[0];
  const NSPoint inView = NSMakePoint(lx * 0.75, target.isFlipped ? ly * 0.75 : target.bounds.size.height - ly * 0.75);
  const NSPoint inWin = [target convertPoint:inView toView:nil];
  for (NSEventType t : { NSEventTypeLeftMouseDown, NSEventTypeLeftMouseUp }) {
    NSEvent* ev = [NSEvent mouseEventWithType:t location:inWin modifierFlags:0 timestamp:[[NSProcessInfo processInfo] systemUptime]
                                 windowNumber:w.windowNumber context:nil eventNumber:0 clickCount:1 pressure:1];
    [w sendEvent:ev];
    pump(0.2);
  }
}

int main(int argc, char** argv)
{
  @autoreleasepool {
    [NSApplication sharedApplication];
    [NSApp setActivationPolicy:NSApplicationActivationPolicyRegular];
    Host H;
    AudioUnit au = Open(H);
    if (!au) return 1;

    // the editor, as Logic gets it
    AudioUnitCocoaViewInfo vi; UInt32 sz = sizeof vi;
    OSStatus e = AudioUnitGetProperty(au, kAudioUnitProperty_CocoaUI, kAudioUnitScope_Global, 0, &vi, &sz);
    if (e) { printf("FAIL: no CocoaUI property (%d)\n", (int)e); return 1; }
    NSURL* url = (__bridge NSURL*)vi.mCocoaAUViewBundleLocation;
    NSString* cls = (__bridge NSString*)vi.mCocoaAUViewClass[0];
    NSBundle* b = [NSBundle bundleWithURL:url];
    Class factoryClass = [b classNamed:cls];
    if (!factoryClass) { printf("FAIL: view factory class not found\n"); return 1; }
    id<AUCocoaUIBase> factory = [[factoryClass alloc] init];
    NSView* v = [factory uiViewForAudioUnit:au withSize:NSMakeSize(0, 0)];
    if (!v) { printf("FAIL: the AU returned no editor view\n"); return 1; }
    printf("view: %.0f x %.0f\n", v.frame.size.width, v.frame.size.height);
    if (std::fabs(v.frame.size.width - 1200) > 1 || std::fabs(v.frame.size.height - kViewH) > 1) { printf("FAIL: expected 1200 x %d (100%%)\n", kViewH); return 1; }

    NSWindow* w = [[NSWindow alloc] initWithContentRect:v.frame styleMask:NSWindowStyleMaskTitled backing:NSBackingStoreBuffered defer:NO];
    [w setContentView:v];
    [w makeKeyAndOrderFront:nil];
    [NSApp activateIgnoringOtherApps:YES];
    pump(3.0);
    long g0 = 0, light = 0, g1 = 0;
    Capture(w, v, argc > 1 ? argv[1] : nullptr, &g0, &light);
    printf("before: green %ld, light %ld\n", g0, light);
    if (light < 1000) { printf("FAIL: the editor drew (almost) nothing\n"); return 1; }
    Click(w, v, 364, 1037);     // LFO 1's On button (layout pixels)
    pump(1.0);
    Capture(w, v, argc > 2 ? argv[2] : nullptr, &g1, &light);
    printf("after the click: green %ld\n", g1);
    if (g1 <= g0) { printf("FAIL: clicking LFO 1's On did not turn it on\n"); return 1; }

    // click the pattern length box, type 48 into the text field it opens, finish editing: the length is 48
    // (this crashed Logic once: the text field asked for a font the editor hadn't loaded)
    Click(w, v, 346, 520);
    pump(0.5);
    NSTextField* field = nil;
    NSMutableArray* todo = [NSMutableArray arrayWithObject:v];
    while (todo.count && !field) {
      NSView* x = todo.lastObject; [todo removeLastObject];
      if ([x isKindOfClass:[NSTextField class]]) field = (NSTextField*)x;
      [todo addObjectsFromArray:x.subviews];
    }
    if (!field) { printf("FAIL: clicking the length box opened no text field\n"); return 1; }
    [field setStringValue:@"48"];
    [w makeFirstResponder:nil];   // ends editing, as Return or a click elsewhere does
    pump(0.5);
    AudioUnitParameterValue len = 0;
    AudioUnitGetParameter(au, kParamLength, kAudioUnitScope_Global, 0, &len);
    printf("length after typing 48: %.0f\n", len);
    if (std::lround(len) != 48) { printf("FAIL: typing a length didn't set it\n"); return 1; }

    // eight seconds of transport: 64 sixteenths, some rests and ties (defaults: Rest 10%, Legato 20%). The click
    // above turned LFO 1 on, which moves Note value, so some notes are 1/32s: up to 128 notes (about 40-76 usually).
    pump(0.5);
    if (!Render(au, H, (int)(8.0 * H.rate / 512))) return 1;
    printf("MIDI out: %d note-ons, %d note-offs\n", H.ons, H.offs);
    if (H.ons < 25 || H.ons > 128) { printf("FAIL: expected 25-128 notes (1/16, moved toward 1/32 by LFO 1, for 8 seconds at 120 BPM)\n"); return 1; }
    if (H.wrong) { printf("FAIL: %d notes were outside C2-C4 or not on channel 1\n", H.wrong); return 1; }
    H.playing = false;
    if (!Render(au, H, 4)) return 1;
    const int onsWhenStopped = H.ons;
    if (!Render(au, H, 200)) return 1;
    if (H.ons != onsWhenStopped) { printf("FAIL: notes after stopping\n"); return 1; }
    if (H.offs < H.ons) { printf("FAIL: %d notes never ended\n", H.ons - H.offs); return 1; }

    // the saved state brings back the same dice: a second instance plays the same notes from the top
    CFPropertyListRef state = nullptr; sz = sizeof state;
    if (AudioUnitGetProperty(au, kAudioUnitProperty_ClassInfo, kAudioUnitScope_Global, 0, &state, &sz) || !state) { printf("FAIL: no saved state\n"); return 1; }
    Host H2;
    AudioUnit au2 = Open(H2);
    if (!au2) return 1;
    if (AudioUnitSetProperty(au2, kAudioUnitProperty_ClassInfo, kAudioUnitScope_Global, 0, &state, sizeof state)) { printf("FAIL: state not accepted\n"); return 1; }
    CFRelease(state);
    pump(0.3);
    if (!Render(au2, H2, (int)(8.0 * H2.rate / 512))) return 1;
    printf("restored instance: %d note-ons\n", H2.ons);
    if (H2.notes != H.notes) { printf("FAIL: the restored instance played different notes\n"); return 1; }

    // Rest at 100%: silence
    AudioUnitSetParameter(au2, kParamRest, kAudioUnitScope_Global, 0, 100.f, 0);
    H2.sampleTime = 0; H2.ons = 0;
    if (!Render(au2, H2, 4)) return 1;   // (a jump back to the start ends what was sounding)
    H2.ons = 0;
    if (!Render(au2, H2, (int)(4.0 * H2.rate / 512))) return 1;
    if (H2.ons != 0) { printf("FAIL: %d notes with Rest at 100%%\n", H2.ons); return 1; }

    [w orderOut:nil];
    AudioUnitUninitialize(au2); AudioComponentInstanceDispose(au2);
    AudioUnitUninitialize(au); AudioComponentInstanceDispose(au);
    printf("editor, MIDI output and saved state OK\n");

    // Out of process, the way Logic on Apple silicon hosts MIDI FX: the plug-in runs in Apple's hosting
    // service and the host gets its editor through a view controller.
    AudioComponentDescription d = { kAudioUnitType_MIDIProcessor, 'MlOd', 'Alts', 0, 0 };
    __block AUAudioUnit* remote = nil;
    __block NSError* remoteErr = nil;
    [AUAudioUnit instantiateWithComponentDescription:d options:kAudioComponentInstantiation_LoadOutOfProcess
                                   completionHandler:^(AUAudioUnit* unit, NSError* err) { remote = unit; remoteErr = err; }];
    for (int i = 0; i < 100 && !remote && !remoteErr; i++) pump(0.1);
    if (!remote) { printf("FAIL: could not load the AU out of process (%s)\n", remoteErr ? remoteErr.localizedDescription.UTF8String : "timeout"); return 1; }
    NSError* allocErr = nil;
    if (![remote allocateRenderResourcesAndReturnError:&allocErr]) { printf("FAIL: out of process: render resources (%s)\n", allocErr.localizedDescription.UTF8String); return 1; }
    printf("out of process: loaded, %lu output bus(es)\n", (unsigned long)remote.outputBusses.count);
    __block NSViewController* vc = nil;
    __block bool answered = false;
    [remote requestViewControllerWithCompletionHandler:^(NSViewController* c) { vc = c; answered = true; }];
    for (int i = 0; i < 100 && !answered; i++) pump(0.1);
    if (!vc) { printf("FAIL: out of process (as Logic hosts MIDI FX): no editor\n"); return 1; }
    NSView* rv = vc.view;
    NSSize vsz = vc.preferredContentSize;
    if (vsz.width < 10) vsz = rv.frame.size;
    printf("out of process: editor %.0f x %.0f\n", vsz.width, vsz.height);
    if (vsz.width < 600 || vsz.height < 300) { printf("FAIL: out of process: the editor is too small (%.0f x %.0f)\n", vsz.width, vsz.height); return 1; }
    NSWindow* w2 = [[NSWindow alloc] initWithContentRect:NSMakeRect(0, 0, vsz.width, vsz.height) styleMask:NSWindowStyleMaskTitled backing:NSBackingStoreBuffered defer:NO];
    [w2 setContentViewController:vc];
    [w2 makeKeyAndOrderFront:nil];
    pump(3.0);
    long rgreen = 0, rlight = 0;
    Capture(w2, w2.contentView, argc > 3 ? argv[3] : nullptr, &rgreen, &rlight);
    printf("out of process: green %ld, light %ld\n", rgreen, rlight);
    if (rlight < 1000 || rgreen < 20) { printf("FAIL: out of process: the editor drew (almost) nothing\n"); return 1; }
    [w2 orderOut:nil];
    [remote deallocateRenderResources];
    printf("out-of-process editor OK\n");
  }
  return 0;
}
