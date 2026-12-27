/*
 * libredwood_torch.dylib: iOS 26 FigFlashlight -> /dev/redwood-torch bridge,
 * a minimal mic-publishing vendor so FigCaptureSourceBackingsProvider can
 * publish the built-in Microphone source (V53/AVCaptureSession.plist 'soun'),
 * and an AudioRemix (SoundAnalysis / ANE) bypass for cameracaptured.
 * Injected into cameracaptured and mediaserverd; inert if /dev/redwood-torch is absent.
 */
#include <CoreFoundation/CoreFoundation.h>
#include <dlfcn.h>
#include <fcntl.h>
#include <mach-o/dyld.h>
#include <objc/message.h>
#include <objc/runtime.h>
#include <pthread.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include <mach-o/dyld.h>
#include <mach-o/loader.h>
#if __has_feature(ptrauth_calls)
#include <ptrauth.h>
#endif

static int torch_fd = -1;
static int console_fd = -1;
static float current_level = 0.0f;
static unsigned torch_log_count = 0;

static Class vendor_cls, device_cls, stream_cls;
static id vendor_singleton;
static id mic_vendor;   /* separate instance: never touches torch_fd / current_level */
static pthread_mutex_t vendor_lock = PTHREAD_MUTEX_INITIALIZER;
static IMP orig_shared_vendor;
static IMP orig_shared_vendor_with_func;

struct objc_block_layout {
	void *isa;
	int flags;
	int reserved;
	void (*invoke)(void *, ...);
	void *descriptor;
};

static void
say(const char *fmt, ...)
{
	char buf[256];
	va_list ap;
	va_start(ap, fmt);
	int n = vsnprintf(buf, sizeof(buf), fmt, ap);
	va_end(ap);
	if (n <= 0) return;
	if (n >= (int)sizeof(buf)) n = (int)sizeof(buf) - 1;
	write(2, buf, (size_t)n);
	if (console_fd >= 0) {
		write(console_fd, buf, (size_t)n);
	}
}

static void
flashlight_set_permille(uint32_t level)
{
	if (torch_fd < 0) return;
	ssize_t w = write(torch_fd, &level, sizeof(level));
	if (w != (ssize_t)sizeof(level) || torch_log_count < 64) {
		torch_log_count++;
		say("redwood-torch: set level %u/1000 (%s)\n", level,
		    w == (ssize_t)sizeof(level) ? "ok" : "WRITE FAILED");
	}
}

static uintptr_t
safe_noop_stub(id self, SEL _cmd)
{
	static unsigned stub_logs = 0;
	if (stub_logs < 40) {
		stub_logs++;
		say("redwood-torch: stubbed -[%s %s] -> 0\n",
		    object_getClassName(self), sel_getName(_cmd));
	}
	return 0;
}

static BOOL
safe_resolve_instance_method(Class cls, __unused SEL _cmd, SEL sel)
{
	say("redwood-torch: resolving unknown selector -[%s %s]\n",
	    class_getName(cls), sel_getName(sel));
	class_addMethod(cls, sel, (IMP)safe_noop_stub, "^v@:");
	return YES;
}

/* iOS 16 signature */
static int
fl_register_client(__unused id self, __unused SEL _cmd, int pid,
    __unused id desc, __unused int prio, __unused BOOL steal,
    __unused BOOL share, __unused id handler)
{
	say("redwood-torch: registerClient pid=%d -> 1\n", pid);
	return 1;
}

/* iOS 26 signature (added clientType:) */
static int
fl_register_client_ios26(__unused id self, __unused SEL _cmd, int pid,
    __unused id desc, __unused int prio, __unused BOOL steal,
    __unused BOOL share, __unused int client_type, __unused id handler)
{
	static unsigned logs = 0;
	if (logs < 16) {
		logs++;
		say("redwood-torch: registerClient26 pid=%d type=%d -> 1\n", pid, client_type);
	}
	return 1;
}

static id
fl_copy_device(__unused id self, __unused SEL _cmd, int client,
    __unused BOOL inform, int *err)
{
	static unsigned logs = 0;
	if (logs < 16) {
		logs++;
		say("redwood-torch: copyDeviceForClient=%d\n", client);
	}
	if (err) *err = 0;
	return class_createInstance(device_cls, 0);
}

/*
 * Mic-publishing placeholder vendor methods (called by CMCapture's
 * FigCaptureSourceBackingsProvider path when mic_vendor is handed out).
 */

/* -copyDeviceForPublishingWithID:error:  (@@:@^i) */
static id
fl_copy_device_for_publishing(__unused id self, __unused SEL _cmd, id deviceID, int *err)
{
	static unsigned logs = 0;
	if (err) *err = 0;
	if (logs < 16) {
		logs++;
		say("redwood-torch: copyDeviceForPublishingWithID -> placeholder\n");
	}
	(void)deviceID;
	/* copy* ownership: caller receives +1 retained instance. */
	return class_createInstance(device_cls, 0);
}

/* -copyStreamsFromDevice:positions:deviceTypes:deviceClientPriority:allowsStreamControlLoss:error: (@@:@@@iB^i) */
static id
fl_copy_streams_from_device(__unused id self, __unused SEL _cmd, __unused id dev,
    __unused id positions, __unused id deviceTypes, __unused int prio,
    __unused BOOL allowLoss, int *err)
{
	static unsigned logs = 0;
	if (logs < 16) {
		logs++;
		say("redwood-torch: copyStreamsFromDevice -> NULL (err -12780)\n");
	}
	if (err) *err = -12780;
	return NULL;
}

/* iOS 16 signature */
static id
fl_copy_stream(__unused id self, __unused SEL _cmd, int pos,
    int type, id dev)
{
	say("redwood-torch: copyStreamForFlashlight pos=%d type=%d dev=%p\n", pos, type, (void *)dev);
	if (dev != NULL && object_getClass(dev) == device_cls) {
		return class_createInstance(stream_cls, 0);
	}
	return NULL;
}

/* iOS 26 signature */
static id
fl_copy_stream_ios26(__unused id self, __unused SEL _cmd, id dev,
    int pos, int type, int *err)
{
	static unsigned logs = 0;
	if (logs < 16) {
		logs++;
		say("redwood-torch: copyStreamWithoutControl26 dev=%p pos=%d type=%d\n", (void *)dev, pos, type);
	}
	if (err) *err = 0;
	if (dev != NULL && object_getClass(dev) == device_cls) {
		return class_createInstance(stream_cls, 0);
	}
	return NULL;
}

/* iOS 16 signature */
static void
fl_take_back(id self, __unused SEL _cmd, __unused id dev,
    __unused int client, __unused BOOL inform)
{
	if (self == mic_vendor) return;   /* never touch the torch for mic vendor */
	current_level = 0.0f;
	flashlight_set_permille(0);
}

/* iOS 26 signature (added prefersDeviceInvalidatedImmediately:) */
static void
fl_take_back_ios26(id self, __unused SEL _cmd, __unused id dev,
    __unused int client, __unused BOOL inform, __unused BOOL immediate)
{
	if (self == mic_vendor) return;   /* never touch the torch for mic vendor */
	current_level = 0.0f;
	flashlight_set_permille(0);
}

static BOOL
fl_active_equals(__unused id self, __unused SEL _cmd, id dev)
{
	return dev == NULL || object_getClass(dev) == device_cls;
}

static BOOL
fl_is_active_default_available(__unused id self, __unused SEL _cmd, __unused id arg)
{
	return YES;
}

static void
fl_prewarm_default_video(__unused id self, __unused SEL _cmd, int pid, id completion)
{
	static unsigned logs = 0;
	if (logs < 16) {
		logs++;
		say("redwood-torch: prewarmDefaultVideoDeviceForPID=%d handler=%p\n", pid, (void *)completion);
	}
	if (completion != NULL) {
		struct objc_block_layout *blk = (struct objc_block_layout *)completion;
		if (blk->invoke != NULL) {
			blk->invoke(blk);
		}
	}
}

static id
fl_stream_supported_props(__unused id self, __unused SEL _cmd)
{
	static CFDictionaryRef empty;
	if (!empty) {
		empty = CFDictionaryCreate(NULL, NULL, NULL, 0,
		    &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
	}
	return (id)empty;
}

static int
fl_stream_set_prop(__unused id self, __unused SEL _cmd, id key, id val)
{
	if (key != NULL && CFGetTypeID((CFTypeRef)key) == CFStringGetTypeID()) {
		if (CFEqual((CFTypeRef)key, CFSTR("TorchLevel"))) {
			float lvl = 0.0f;
			if (val != NULL && CFGetTypeID((CFTypeRef)val) == CFNumberGetTypeID()) {
				CFNumberGetValue((CFNumberRef)val, kCFNumberFloatType, &lvl);
			}
			if (lvl < 0.0f) lvl = 0.0f;
			if (lvl > 1.0f) lvl = 1.0f;
			current_level = lvl;
			flashlight_set_permille((uint32_t)(lvl * 1000.0f + 0.5f));
		} else {
			char kbuf[64] = {0};
			CFStringGetCString((CFStringRef)key, kbuf, sizeof(kbuf), kCFStringEncodingUTF8);
			say("redwood-torch: stream setProperty key=%s\n", kbuf);
		}
	}
	return 0;
}

static id
fl_stream_copy_prop(__unused id self, __unused SEL _cmd, id key, int *err)
{
	if (err) *err = 0;
	if (key != NULL && CFEqual((CFTypeRef)key, CFSTR("TorchLevel"))) {
		return (id)CFNumberCreate(NULL, kCFNumberFloatType, &current_level);
	}
	return NULL;
}

/*
 * The flashlight's stand-in vendor must go to FigFlashlight alone. CMCapture's
 * capture stack (+[BWFigCaptureDeviceVendor sharedCaptureDeviceVendor], 49 call
 * sites in 23G90) expects the real vendor (camera present) or nil (no camera):
 * on this port the original returns nil, and handing the capture session's
 * FigCaptureSession a fake flashlight vendor makes it call methods the fake
 * does not have (e.g. -[RedwoodFlashlightVendor unregisterClient:] at
 * FigCaptureSession teardown, stubbed to 0).  Only the callers inside
 * FigFlashlight.m (the ten call sites listed below, verified by disassembling
 * CMCapture 23G90: LC_UUID 3E1D7CB2-F19E-37B5-853E-6D007A218507) receive the
 * fake; every other caller gets the original return value unchanged.
 *
 * Unslid CMCapture (__TEXT vmaddr 0x1ae946000) functions whose call sites of
 * +[BWFigCaptureDeviceVendor sharedCaptureDeviceVendor] are FigFlashlight's:
 *   0x1aead35e4-0x1aead47c4  FigFlashlightCreate and its create/teardown helpers
 *                            (sites 0x1aead3c5c, 0x1aead403c, 0x1aead431c,
 *                             0x1aead442c, 0x1aead4588, 0x1aead45ac, 0x1aead45d4)
 *   0x1ae9847c4-0x1ae985038  flashlight_videoDeviceAvailabilityListener
 *                            (sites 0x1ae984aa4, 0x1ae984c98)
 *   0x1ae986110-0x1ae9862e4  FigFlashlight device release / takeBackDevice:...
 *                            (site 0x1ae986180)
 *
 * Separately, the mic-publishing path in FigCaptureSourceBackingsProvider gets
 * its OWN vendor instance (mic_vendor), only at these two exact call sites
 * (RA of bl +[BWFigCaptureDeviceVendor sharedCaptureDeviceVendor]):
 *   0x244ac8  _csu_createSourceInfoDictionariesFromAVCaptureSessionPlistForCaptureDeviceIDs
 *             (site 0x1aeb8aac4; next 0x1aeb8aac8 - base)
 *   0x46ae2c  -[FigCaptureSourceStreamsContainer _populateStreamsFromDeviceVendorForPosition:...]
 *             (site 0x1aedb0e28; next 0x1aedb0e2c - base)
 * so copyDeviceForPublishingWithID:@"Default" returns a placeholder device
 * and the V53/AVCaptureSession.plist 'soun'/Microphone source gets published.
 * Every other caller still gets the original return value (nil).
 */
#define CMCAPTURE_IMAGE_BASE 0x1ae946000UL
#define MIC_PUBLISH_CALLER_COPY_DEVICE  0x244ac8UL
#define MIC_PUBLISH_CALLER_POPULATE     0x46ae2cUL
static const struct {
	uintptr_t lo, hi;
} flashlight_code[] = {
	{ 0x1aead35e4UL, 0x1aead47c4UL },
	{ 0x1ae9847c4UL, 0x1ae985038UL },
	{ 0x1ae986110UL, 0x1ae9862e4UL },
};

static bool cmcapture_located;
static bool cmcapture_found;
static uintptr_t cmcapture_slide;
static unsigned non_flashlight_logs;

static void
locate_cmcapture(void)
{
	if (cmcapture_located) return;
	cmcapture_located = true;
	uint32_t count = _dyld_image_count();
	for (uint32_t i = 0; i < count; i++) {
		const char *name = _dyld_get_image_name(i);
		if (name == NULL || strstr(name, "/CMCapture.framework/CMCapture") == NULL) continue;
		const struct mach_header *mh = _dyld_get_image_header(i);
		if (mh == NULL) continue;
		cmcapture_slide = (uintptr_t)mh - CMCAPTURE_IMAGE_BASE;
		cmcapture_found = true;
		return;
	}
}

static bool
caller_is_fig_flashlight(void *ra, uintptr_t *offset_out)
{
	locate_cmcapture();
	if (!cmcapture_found) return false;
	uintptr_t a = (uintptr_t)ra;
#if __has_feature(ptrauth_calls)
	a = (uintptr_t)ptrauth_strip((void *)a, ptrauth_key_return_address);
#endif
	uintptr_t unslid = a - cmcapture_slide;
	if (offset_out != NULL) *offset_out = unslid;
	for (size_t i = 0; i < sizeof(flashlight_code) / sizeof(flashlight_code[0]); i++) {
		if (unslid >= flashlight_code[i].lo && unslid < flashlight_code[i].hi) return true;
	}
	return false;
}

static bool
caller_is_mic_publishing(uintptr_t unslid)
{
	uintptr_t off = unslid - CMCAPTURE_IMAGE_BASE;
	return off == MIC_PUBLISH_CALLER_COPY_DEVICE || off == MIC_PUBLISH_CALLER_POPULATE;
}

static id
get_flashlight_vendor(void)
{
	pthread_mutex_lock(&vendor_lock);
	if (vendor_singleton == NULL && vendor_cls != Nil) {
		vendor_singleton = class_createInstance(vendor_cls, 0);
		say("redwood-torch: created RedwoodFlashlightVendor for FigFlashlight\n");
	}
	pthread_mutex_unlock(&vendor_lock);
	return vendor_singleton;
}

static id
get_mic_vendor(void)
{
	pthread_mutex_lock(&vendor_lock);
	if (mic_vendor == NULL && vendor_cls != Nil) {
		mic_vendor = class_createInstance(vendor_cls, 0);
		say("redwood-torch: created dedicated RedwoodFlashlightVendor for mic publishing\n");
	}
	pthread_mutex_unlock(&vendor_lock);
	return mic_vendor;
}

static unsigned mic_vendor_logs;

static id
hook_shared_vendor(id self, SEL _cmd)
{
	void *ra = __builtin_return_address(0);
	id v = orig_shared_vendor ? ((id (*)(id, SEL))orig_shared_vendor)(self, _cmd) : NULL;
	if (v != NULL) return v;
	uintptr_t off = 0;
	if (caller_is_fig_flashlight(ra, &off)) {
		return get_flashlight_vendor();
	}
	if (off != 0 && caller_is_mic_publishing(off)) {
		if (mic_vendor_logs < 32) {
			mic_vendor_logs++;
			say("redwood-torch: sharedCaptureDeviceVendor from CMCapture+%#lx -> mic vendor\n",
			    (unsigned long)(off - CMCAPTURE_IMAGE_BASE));
		}
		return get_mic_vendor();
	}
	if (non_flashlight_logs < 32) {
		non_flashlight_logs++;
		if (off != 0) {
			say("redwood-torch: sharedCaptureDeviceVendor from CMCapture+%#lx -> nil (not FigFlashlight)\n",
			    (unsigned long)(off - CMCAPTURE_IMAGE_BASE));
		} else {
			say("redwood-torch: sharedCaptureDeviceVendor from outside CMCapture -> nil\n");
		}
	}
	return NULL;
}

static id
hook_shared_vendor_with_func(id self, SEL _cmd, void *fn)
{
	void *ra = __builtin_return_address(0);
	id v = orig_shared_vendor_with_func ?
	    ((id (*)(id, SEL, void *))orig_shared_vendor_with_func)(self, _cmd, fn) : NULL;
	if (v != NULL) return v;
	uintptr_t off = 0;
	if (caller_is_fig_flashlight(ra, &off)) {
		return get_flashlight_vendor();
	}
	if (off != 0 && caller_is_mic_publishing(off)) {
		if (mic_vendor_logs < 32) {
			mic_vendor_logs++;
			say("redwood-torch: sharedCaptureDeviceVendorWithDefaultDeviceCreateFunction from CMCapture+%#lx -> mic vendor\n",
			    (unsigned long)(off - CMCAPTURE_IMAGE_BASE));
		}
		return get_mic_vendor();
	}
	if (non_flashlight_logs < 32) {
		non_flashlight_logs++;
		if (off != 0) {
			say("redwood-torch: sharedCaptureDeviceVendorWithDefaultDeviceCreateFunction from CMCapture+%#lx -> nil (not FigFlashlight)\n",
			    (unsigned long)(off - CMCAPTURE_IMAGE_BASE));
		} else {
			say("redwood-torch: sharedCaptureDeviceVendorWithDefaultDeviceCreateFunction from outside CMCapture -> nil\n");
		}
	}
	return NULL;
}

static int
fl_active_client_priority(__unused id self, __unused SEL _cmd)
{
	return 0;
}

/*
 * AudioRemix (Cinematic Audio / SoundAnalysis on the ANE) bypass for cameracaptured.
 *
 * With the microphone now publishing (wip35e) the first audio buffers reach
 * BWAudioRemixAnalysisMetadataNode, which creates a SoundAnalysis remix session.
 * On iOS 26 (CMC Capture 23G90) that session-creation path is a deterministic
 * reentrant-queue crash:
 *   -[AudioRemixSessionManager startNewSessionBlocking]   (CMCapture __TEXT base 0x1ae946000:
 *                                                        unslid 0x1aeaf5190 = CMCapture+0x1af190)
 *     -> [SNMovieRemixRequest runRequest:completionHandler:] completes synchronously
 *     -> -[AudioRemixSessionManager _handleSessionCreated:] (0x1aeaf5604)
 *        -> dispatch_sync(manager->_workQueue)  block 0x1aeaf5738
 *           creates AudioRemixSubscriber and sends -activate (0x1aeaf4d1c)
 *           -> dispatch_sync(subscriber->_workQueue) { [session subscribeWithFinalResultHandler:completionHandler:] }
 *           -> Combine/SNMovieRemixSubscription fires the completion synchronously on
 *              that same _workQueue -> -[AudioRemixSubscriber handleReceiveCompletion:]
 *              (0x1aeaf49a8) asserts _FigIsNotCurrentDispatchQueue(_workQueue)
 *              (BWAudioRemixAnalysisMetadataNode.m:510, 0x1aeaf49f4 / 0x1aeaf4ac0)
 *              and then calls dispatch_sync(_workQueue) at 0x1aeaf4a5c anyway
 *              -> libdispatch reentrant trap (SIGTRAP, signal 5).
 *
 * The node only submits audio to SoundAnalysis when
 * -[AudioRemixSessionManager sessionReady] (0x1aeaf5000, returns self->_session != nil)
 * is YES, and the session is created only by startNewSessionBlocking.  Returning
 * noErr (0) from startNewSessionBlocking without creating a session therefore:
 *   * renderSampleBuffer:forInput: (0x1aeaf5e24): every audio buffer is forwarded
 *     downstream via -[BWNodeOutput emitSampleBuffer:] (0x1aeaf5ff4 skip path, and
 *     the 0x1aed32d3c helper used after the start marker); submitAudioBuffer: is
 *     gated twice by sessionReady (0x1aeaf5f10, 0x1aeaf6048) and never runs.
 *   * didReachEndOfDataForConfigurationID:input: (0x1aeaf5d9c): abortSessionIfNeeded
 *     (0x1aeaf557c) returns immediately while _session == nil (no semaphore wait);
 *     setFormatSampleRate:andChannelCount: only stores ivars.
 *   * finishAndGetResultsBlockingWithStartingPTS:andEndingPTS: (0x1aeaf50c4) would
 *     take its "no subscriber" error branch (FigSignalErrorAt, 668); its only
 *     caller ignores the return value, so stubbing it to 0 avoids the spurious
 *     error log with no side effect.
 * AudioRemixSubscriber is allocated in exactly one place (0x1aeaf57e8, inside
 * _handleSessionCreated:'s block, which is reached only from startNewSessionBlocking's
 * completion block at 0x1aeaf53b4).  With no session there is no subscriber, so
 * handleReceiveCompletion: is unreachable and is deliberately left untouched.
 * All three startNewSessionBlocking call sites (0x1aeaf613c, 0x1aed32448,
 * 0x1aed32cc8) treat 0 as success.
 */
static unsigned ar_start_logs, ar_finish_logs;
static IMP orig_ar_start_session;
static IMP orig_ar_finish_results;

/* -[AudioRemixSessionManager startNewSessionBlocking] -> int (OSStatus) */
static int
ar_start_new_session_blocking(__unused id self, __unused SEL _cmd)
{
	if (ar_start_logs < 8) {
		ar_start_logs++;
		say("redwood-torch: AudioRemixSessionManager startNewSessionBlocking -> 0 (bypassed; no ANE)\n");
	}
	return 0;
}

/* -[AudioRemixSessionManager finishAndGetResultsBlockingWithStartingPTS:andEndingPTS:] -> int
 * (two const CMTime * arguments; unused). */
static int
ar_finish_and_get_results(__unused id self, __unused SEL _cmd,
    __unused const void *starting_pts, __unused const void *ending_pts)
{
	if (ar_finish_logs < 8) {
		ar_finish_logs++;
		say("redwood-torch: AudioRemixSessionManager finishAndGetResultsBlockingWithStartingPTS:andEndingPTS: -> 0 (no session)\n");
	}
	return 0;
}

static void
try_hook_audioremix(void)
{
	static bool hooked_start = false, hooked_finish = false;
	Class cls = objc_getClass("AudioRemixSessionManager");
	if (!cls) return;

	if (!hooked_start) {
		Method m = class_getInstanceMethod(cls, sel_registerName("startNewSessionBlocking"));
		if (m) {
			orig_ar_start_session = method_setImplementation(m, (IMP)ar_start_new_session_blocking);
			hooked_start = true;
			say("redwood-torch: hooked -[AudioRemixSessionManager startNewSessionBlocking]\n");
		}
	}
	if (!hooked_finish) {
		Method m = class_getInstanceMethod(cls,
		    sel_registerName("finishAndGetResultsBlockingWithStartingPTS:andEndingPTS:"));
		if (m) {
			orig_ar_finish_results = method_setImplementation(m, (IMP)ar_finish_and_get_results);
			hooked_finish = true;
			say("redwood-torch: hooked -[AudioRemixSessionManager finishAndGetResultsBlockingWithStartingPTS:andEndingPTS:]\n");
		}
	}
}

static void
attach_safe_resolver(Class cls)
{
	Class meta = object_getClass((id)cls);
	if (meta) {
		class_addMethod(meta, sel_registerName("resolveInstanceMethod:"),
		    (IMP)safe_resolve_instance_method, "B@::");
	}
}

static void
setup_classes(void)
{
	Class ns = objc_getClass("NSObject");
	if (!ns) return;

	vendor_cls = objc_allocateClassPair(ns, "RedwoodFlashlightVendor", 0);
	if (vendor_cls) {
		class_addMethod(vendor_cls,
		    sel_registerName("registerClientWithPID:clientDescription:clientPriority:canStealFromClientsWithSamePriority:deviceSharingWithOtherClientsAllowed:deviceAvailabilityChangedHandler:"),
		    (IMP)fl_register_client, "i@:i@iBB@");
		class_addMethod(vendor_cls,
		    sel_registerName("registerClientWithPID:clientDescription:clientPriority:canStealFromClientsWithSamePriority:deviceSharingWithOtherClientsAllowed:clientType:deviceAvailabilityChangedHandler:"),
		    (IMP)fl_register_client_ios26, "i@:i@iBBi@");
		class_addMethod(vendor_cls,
		    sel_registerName("copyDeviceForClient:informClientWhenDeviceAvailableAgain:error:"),
		    (IMP)fl_copy_device, "@@:iB^i");
		class_addMethod(vendor_cls,
		    sel_registerName("copyDeviceForPublishingWithID:error:"),
		    (IMP)fl_copy_device_for_publishing, "@@:@^i");
		class_addMethod(vendor_cls,
		    sel_registerName("copyStreamsFromDevice:positions:deviceTypes:deviceClientPriority:allowsStreamControlLoss:error:"),
		    (IMP)fl_copy_streams_from_device, "@@:@@@iB^i");
		class_addMethod(vendor_cls,
		    sel_registerName("copyStreamForFlashlightWithPosition:deviceType:forDevice:"),
		    (IMP)fl_copy_stream, "@@:ii@");
		class_addMethod(vendor_cls,
		    sel_registerName("copyStreamWithoutControlFromDevice:position:deviceType:error:"),
		    (IMP)fl_copy_stream_ios26, "@@:@ii^i");
		class_addMethod(vendor_cls,
		    sel_registerName("takeBackDevice:forClient:informClientWhenDeviceAvailableAgain:"),
		    (IMP)fl_take_back, "v@:@iB");
		class_addMethod(vendor_cls,
		    sel_registerName("takeBackDevice:forClient:informClientWhenDeviceAvailableAgain:prefersDeviceInvalidatedImmediately:"),
		    (IMP)fl_take_back_ios26, "v@:@iBB");
		class_addMethod(vendor_cls,
		    sel_registerName("activeClientPriority"),
		    (IMP)fl_active_client_priority, "i@:");
		class_addMethod(vendor_cls,
		    sel_registerName("activeDeviceEquals:"),
		    (IMP)fl_active_equals, "B@:@");
		class_addMethod(vendor_cls,
		    sel_registerName("isActiveDefaultDeviceAvailableToFlashlight:"),
		    (IMP)fl_is_active_default_available, "B@:@");
		class_addMethod(vendor_cls,
		    sel_registerName("prewarmDefaultVideoDeviceForPID:completionHandler:"),
		    (IMP)fl_prewarm_default_video, "v@:i@");
		attach_safe_resolver(vendor_cls);
		objc_registerClassPair(vendor_cls);
	}

	device_cls = objc_allocateClassPair(ns, "RedwoodFlashlightDevice", 0);
	if (device_cls) {
		attach_safe_resolver(device_cls);
		objc_registerClassPair(device_cls);
	}

	stream_cls = objc_allocateClassPair(ns, "RedwoodFlashlightStream", 0);
	if (stream_cls) {
		class_addMethod(stream_cls, sel_registerName("supportedProperties"),
		    (IMP)fl_stream_supported_props, "@@:");
		class_addMethod(stream_cls, sel_registerName("setProperty:value:"),
		    (IMP)fl_stream_set_prop, "i@:@@");
		class_addMethod(stream_cls, sel_registerName("copyProperty:error:"),
		    (IMP)fl_stream_copy_prop, "@@:@^i");
		attach_safe_resolver(stream_cls);
		objc_registerClassPair(stream_cls);
	}
}

static void
try_hook_vendor(void)
{
	static bool hooked_sv = false, hooked_svf = false;
	Class cls = objc_getClass("BWFigCaptureDeviceVendor");
	if (!cls) return;

	if (!hooked_sv) {
		Method m = class_getClassMethod(cls, sel_registerName("sharedCaptureDeviceVendor"));
		if (m) {
			orig_shared_vendor = method_setImplementation(m, (IMP)hook_shared_vendor);
			hooked_sv = true;
			say("redwood-torch: hooked +[BWFigCaptureDeviceVendor sharedCaptureDeviceVendor]\n");
		}
	}
	if (!hooked_svf) {
		Method m = class_getClassMethod(cls,
		    sel_registerName("sharedCaptureDeviceVendorWithDefaultDeviceCreateFunction:"));
		if (m) {
			orig_shared_vendor_with_func = method_setImplementation(m, (IMP)hook_shared_vendor_with_func);
			hooked_svf = true;
			say("redwood-torch: hooked +[BWFigCaptureDeviceVendor sharedCaptureDeviceVendorWithDefaultDeviceCreateFunction:]\n");
		}
	}
}

static void
on_image_added(__unused const struct mach_header *mh, __unused intptr_t vmaddr_slide)
{
	try_hook_vendor();
	try_hook_audioremix();
}

__attribute__((constructor))
static void
redwood_torch_dylib_init(void)
{
	const char *prog = getprogname();
	if (!prog || (strcmp(prog, "cameracaptured") != 0 && strcmp(prog, "mediaserverd") != 0)) {
		return;
	}
	torch_fd = open("/dev/redwood-torch", O_WRONLY | O_CLOEXEC);
	if (torch_fd < 0) {
		return;
	}
	console_fd = open("/dev/console", O_WRONLY | O_CLOEXEC);
	/* cameracaptured's stderr already goes to /dev/console: don't print each line twice. */
	if (console_fd >= 0) {
		struct stat se, sc;
		if (fstat(2, &se) == 0 && fstat(console_fd, &sc) == 0 &&
		    se.st_dev == sc.st_dev && se.st_rdev == sc.st_rdev) {
			close(console_fd);
			console_fd = -1;
		}
	}
	say("redwood-torch: active in %s (pid %d, fd %d)\n", prog, getpid(), torch_fd);
	setup_classes();
	(void)dlopen("/System/Library/PrivateFrameworks/CMCapture.framework/CMCapture", RTLD_LAZY | RTLD_GLOBAL);
	try_hook_vendor();
	try_hook_audioremix();
	_dyld_register_func_for_add_image(on_image_added);
}
