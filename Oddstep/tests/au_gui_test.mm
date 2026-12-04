// Hosts the installed Oddstep Audio Unit like Logic does with a MIDI FX: instantiate, initialize, open its
// Cocoa editor, click a step into track A, then play two seconds of transport at 120 BPM and check that
// notes come out of the MIDI output (channel 1, C1 = 36), and that they stop when the transport stops.
// Then opens it out of process, as Logic on Apple silicon hosts MIDI FX, and checks its editor draws.
// Saves pictures of the editor. Usage: au_gui_test before.png after.png out-of-process.png
// SPDX-License-Identifier: MIT
#import <Cocoa/Cocoa.h>
#import <AudioToolbox/AudioToolbox.h>
#import <AudioUnit/AUCocoaUIView.h>
#import <CoreAudioKit/CoreAudioKit.h>
#include <cmath>
#include <cstdio>
#include <initializer_list>

// Built for Oddstep by default; Oddstep One's workflow passes its own subtype, click point and note.
#ifndef ODD_ARP
#define ODD_ARP 0
#endif
#ifndef ODD_VIEW_H
#define ODD_VIEW_H 804       // editor height at 100%
#endif
#ifndef ODD_SUBTYPE
#define ODD_SUBTYPE 'OdSp'
#define ODD_CLICK_Y 180      // track A, step 1 (layout pixels)
#define ODD_NOTE 36          // track A's default note (C1)
#endif

static void pump(double sec) { [[NSRunLoop currentRunLoop] runUntilDate:[NSDate dateWithTimeIntervalSinceNow:sec]]; }

static bool Capture(NSWindow* w, NSView* v, const char* path, long* red, long* light) {
  NSBitmapImageRep* rep = nil;
  char cmd[512];
  snprintf(cmd, sizeof cmd, "screencapture -x -o -l %ld /tmp/oddstep_editor_cap.png", (long)[w windowNumber]);
  NSData* data = system(cmd) == 0 ? [NSData dataWithContentsOfFile:@"/tmp/oddstep_editor_cap.png"] : nil;
  if (data) rep = [NSBitmapImageRep imageRepWithData:data];
  if (!rep) {
    rep = [v bitmapImageRepForCachingDisplayInRect:v.bounds];
    [v cacheDisplayInRect:v.bounds toBitmapImageRep:rep];
    printf("capture: cacheDisplayInRect\n");
  }
  *red = *light = 0;
  for (NSInteger y = 0; y < rep.pixelsHigh; y += 4)
    for (NSInteger x = 0; x < rep.pixelsWide; x += 4) {
      NSColor* c = [[rep colorAtX:x y:y] colorUsingColorSpace:[NSColorSpace sRGBColorSpace]];
      if (!c) continue;
      if (c.redComponent > 0.6 && c.greenComponent < 0.25 && c.blueComponent < 0.3) (*red)++;
      if (c.redComponent + c.greenComponent + c.blueComponent > 2.4) (*light)++;
    }
  if (path) {
    NSData* png = [rep representationUsingType:NSBitmapImageFileTypePNG properties:@{}];
    [png writeToFile:[NSString stringWithUTF8String:path] atomically:YES];
    printf("saved %s (%ld x %ld)\n", path, (long)rep.pixelsWide, (long)rep.pixelsHigh);
  }
  return true;
}

// ---- a host: transport and MIDI output
static double gSampleTime = 0, gTempo = 120, gRate = 44100;
static bool gPlaying = true;
static int gNoteOns = 0, gNoteOffs = 0, gWrongNote = 0;

static OSStatus BeatAndTempo(void*, Float64* beat, Float64* tempo) {
  if (beat) *beat = gSampleTime / gRate * gTempo / 60.0;
  if (tempo) *tempo = gTempo;
  return noErr;
}
static OSStatus Transport2(void*, Boolean* playing, Boolean* recording, Boolean* changed, Float64* sampleInTimeline,
                           Boolean* cycling, Float64* cycleStart, Float64* cycleEnd) {
  if (playing) *playing = gPlaying;
  if (recording) *recording = false;
  if (changed) *changed = false;
  if (sampleInTimeline) *sampleInTimeline = gSampleTime;
  if (cycling) *cycling = false;
  if (cycleStart) *cycleStart = 0;
  if (cycleEnd) *cycleEnd = 0;
  return noErr;
}
static OSStatus Transport1(void*, Boolean* playing, Boolean* changed, Float64* sampleInTimeline, Boolean* cycling,
                           Float64* cycleStart, Float64* cycleEnd) {
  return Transport2(nullptr, playing, nullptr, changed, sampleInTimeline, cycling, cycleStart, cycleEnd);
}
static OSStatus MusicalTime(void*, UInt32* deltaNext, Float32* num, UInt32* den, Float64* downBeat) {
  if (deltaNext) *deltaNext = 0;
  if (num) *num = 4;
  if (den) *den = 4;
  if (downBeat) *downBeat = 0;
  return noErr;
}
static OSStatus MidiOut(void*, const AudioTimeStamp*, UInt32, const MIDIPacketList* list) {
  const MIDIPacket* p = &list->packet[0];
  for (UInt32 i = 0; i < list->numPackets; i++) {
    for (UInt16 k = 0; k + 2 < p->length; k += 3) {
      const Byte s = p->data[k] & 0xF0;
#if ODD_ARP
      if (s == 0x90 && p->data[k + 2] > 0) { gNoteOns++; const int n = p->data[k + 1]; if ((n != 60 && n != 64 && n != 67) || (p->data[k] & 15) != 0) gWrongNote++; }
#else
      if (s == 0x90 && p->data[k + 2] > 0) { gNoteOns++; if (p->data[k + 1] != ODD_NOTE || (p->data[k] & 15) != 0) gWrongNote++; }
#endif
      else if (s == 0x80 || (s == 0x90 && p->data[k + 2] == 0)) gNoteOffs++;
    }
    p = MIDIPacketNext(p);
  }
  return noErr;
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
    AudioComponentDescription d = { kAudioUnitType_MIDIProcessor, ODD_SUBTYPE, 'Alts', 0, 0 };
    AudioComponent c = AudioComponentFindNext(nullptr, &d);
    if (!c) { printf("FAIL: the AU (aumi) was not found\n"); return 1; }
    AudioUnit au = nullptr;
    OSStatus e = AudioComponentInstanceNew(c, &au);
    printf("instance: %d\n", (int)e); if (e) return 1;
    UInt32 maxFrames = 512; AudioUnitSetProperty(au, kAudioUnitProperty_MaximumFramesPerSlice, kAudioUnitScope_Global, 0, &maxFrames, sizeof maxFrames);
    HostCallbackInfo hc = {};
    hc.beatAndTempoProc = BeatAndTempo;
    hc.musicalTimeLocationProc = MusicalTime;
    hc.transportStateProc = Transport1;     // iPlug2 reads this one; Logic provides both
    hc.transportStateProc2 = Transport2;
    e = AudioUnitSetProperty(au, kAudioUnitProperty_HostCallbacks, kAudioUnitScope_Global, 0, &hc, sizeof hc);
    printf("host callbacks: %d\n", (int)e);
    AUMIDIOutputCallbackStruct mo = { MidiOut, nullptr };
    e = AudioUnitSetProperty(au, kAudioUnitProperty_MIDIOutputCallback, kAudioUnitScope_Global, 0, &mo, sizeof mo);
    if (e) { printf("FAIL: no MIDI output callback (%d)\n", (int)e); return 1; }
    e = AudioUnitInitialize(au); printf("initialize: %d\n", (int)e); if (e) return 1;

    // the editor, as Logic gets it
    AudioUnitCocoaViewInfo vi; UInt32 sz = sizeof vi;
    e = AudioUnitGetProperty(au, kAudioUnitProperty_CocoaUI, kAudioUnitScope_Global, 0, &vi, &sz);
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
    if (std::fabs(v.frame.size.width - 1200) > 1 || std::fabs(v.frame.size.height - ODD_VIEW_H) > 1) { printf("FAIL: expected 1200 x %d (100%%)\n", ODD_VIEW_H); return 1; }

    NSWindow* w = [[NSWindow alloc] initWithContentRect:v.frame styleMask:NSWindowStyleMaskTitled backing:NSBackingStoreBuffered defer:NO];
    [w setContentView:v];
    [w makeKeyAndOrderFront:nil];
    [NSApp activateIgnoringOtherApps:YES];
    pump(3.0);
    long red0 = 0, light = 0, red1 = 0;
    Capture(w, v, argc > 1 ? argv[1] : nullptr, &red0, &light);
    printf("before: red %ld, light %ld\n", red0, light);
    if (light < 1000) { printf("FAIL: the editor drew (almost) nothing\n"); return 1; }

#if ODD_ARP
    // an arpeggiator: hold C-E-G (MIDI in), expect the arp of it out
    for (int n : { 60, 64, 67 }) MusicDeviceMIDIEvent(au, 0x90, (UInt32)n, 100, 0);
    pump(1.0);
    red1 = red0 + 1;
#else
    Click(w, v, 332, ODD_CLICK_Y);     // step 1
    pump(1.0);
#if !ODD_ARP
    Capture(w, v, argc > 2 ? argv[2] : nullptr, &red1, &light);
    printf("after the click: red %ld\n", red1);
#endif
    if (red1 <= red0) { printf("FAIL: clicking a step did not turn it on\n"); return 1; }
#endif

    // two seconds of transport: four bars of a one-step pattern -> 4 notes (pattern length 16)
    static float L[512], R[512];
    struct { AudioBufferList list; AudioBuffer second; } abl;
    AudioTimeStamp ts = {}; ts.mFlags = kAudioTimeStampSampleTimeValid;
    auto render = [&](int blocks) -> bool {
      for (int i = 0; i < blocks; i++) {
        abl.list.mNumberBuffers = 2;
        abl.list.mBuffers[0] = { 1, sizeof L, L }; abl.second = { 1, sizeof R, R };
        AudioUnitRenderActionFlags fl = 0;
        ts.mSampleTime = gSampleTime;
        const OSStatus r = AudioUnitRender(au, &fl, &ts, 0, 512, &abl.list);
        if (r) { printf("FAIL: render %d\n", (int)r); return false; }
        gSampleTime += 512;
      }
      return true;
    };
    pump(0.5);   // let the audio side pick up the edit
    if (!render((int)(8.0 * gRate / 512))) return 1;   // 8 seconds = 4 bars at 120 BPM
    printf("MIDI out: %d note-ons, %d note-offs\n", gNoteOns, gNoteOffs);
#if ODD_ARP
    if (gNoteOns < 60 || gNoteOns > 68) { printf("FAIL: expected about 64 arp notes (1/16 for 8 seconds at 120 BPM)\n"); return 1; }
#else
    if (gNoteOns < 3 || gNoteOns > 5) { printf("FAIL: expected about 4 notes\n"); return 1; }
#endif
    if (gWrongNote) { printf("FAIL: %d notes were not C1 on channel 1\n", gWrongNote); return 1; }
    gPlaying = false;
#if ODD_ARP
    for (int n : { 60, 64, 67 }) MusicDeviceMIDIEvent(au, 0x80, (UInt32)n, 0, 0);   // keys up: the arp stops
#endif
    if (!render(4)) return 1;
    const int onsWhenStopped = gNoteOns;
    if (!render(200)) return 1;
    if (gNoteOns != onsWhenStopped) { printf("FAIL: notes after stopping\n"); return 1; }
    if (gNoteOffs < gNoteOns) { printf("FAIL: %d notes never ended\n", gNoteOns - gNoteOffs); return 1; }

    [w orderOut:nil];
    AudioUnitUninitialize(au);
    AudioComponentInstanceDispose(au);
    printf("editor and MIDI output OK\n");

    // Out of process, the way Logic on Apple silicon hosts MIDI FX: the plug-in runs in Apple's hosting
    // service and the host gets its editor through a view controller.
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
    long rred = 0, rlight = 0;
    Capture(w2, w2.contentView, argc > 3 ? argv[3] : nullptr, &rred, &rlight);
    printf("out of process: red %ld, light %ld\n", rred, rlight);
    if (rlight < 1000 || rred < 20) { printf("FAIL: out of process: the editor drew (almost) nothing\n"); return 1; }
    [w2 orderOut:nil];
    [remote deallocateRenderResources];
    printf("out-of-process editor OK\n");
  }
  return 0;
}
