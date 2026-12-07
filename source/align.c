#define WIN32_LEAN_AND_MEAN
#include <math.h>
#include <openxr/openxr_loader_negotiation.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include <windows.h>
#include "geometry.h"
#include <wchar.h>

typedef XrVector3f Point;
typedef struct {
    Point left, right;
} Pair;

typedef struct {
    int count;
    XrTime first, last;
    Pair anchor;
    double sum[2][3];
} Samples;

static Profile profile;
static Samples samples;
// Only the most recent tracked positions in the current reference space are eligible.
static struct { XrTime time; Pair pair; } history[192];
static int head, count;
static XrSpace historyBase;
static bool resume, tracking;
static bool autoRequest, autoAttempted, lostTracking;
static XrTime autoStart;
static XrTime lastFrame, retryAt;
static int resumes, stopRetries, idleFrames;
static wchar_t logPath[32768];
static wchar_t profilePath[32768];
static SRWLOCK lock = SRWLOCK_INIT;
static PFN_xrGetInstanceProcAddr nextProc;
static PFN_xrCreateAction createAction;
static PFN_xrCreateActionSpace createSpace;
static PFN_xrLocateSpace locate;
static PFN_xrLocateViews views;
static PFN_xrGetActionStateBoolean button;
static PFN_xrDestroyInstance destroy;
static XrAction left, right, stick;
static XrSpace leftSpace, rightSpace;
static bool active, queried, finished, pendingStop, releaseButton, ready;
static XrTime start, pairTime;
static XrSpace pairBase;
static Pair result;
static ULONGLONG stopAfter;
static bool warned, passthrough, announced;
static unsigned waitingFrames;
static void report(const char *message) {
    FILE *file = _wfopen(logPath, L"a");
    if (file) {
        fprintf(file, "%s\n", message);
        fclose(file);
    }
}

static bool readProfile(void) {
    char values[200];
    FILE *file = _wfopen(profilePath, L"r");
    if (!file)
        return false;
    bool ok = fgets(values, sizeof values, file) != NULL;
    fclose(file);
    if (!ok)
        return false;
    Profile p;
    char extra;
    if (sscanf(values, "%lf %lf %lf %lf %lf %lf %lf %d %c", &p.width, &p.right, &p.forward, &p.up,
               &p.yaw, &p.span, &p.dy, &p.automatic, &extra) != 8 || !validProfile(p))
        return false;
    profile = p;
    return true;
}

static double distance(Point a, Point b) { return hypot(hypot(a.x - b.x, a.z - b.z), a.y - b.y); }

static bool credible(Point p) { return fabs(p.x) < 1000 && fabs(p.y) < 1000 && fabs(p.z) < 1000; }

// Average a short, continuous window. Never substitute an old pose for missing tracking.
static bool sample(XrTime time, Pair p, Pair *out) {
    double span = hypot(p.right.x - p.left.x, p.right.z - p.left.z);
    if (!credible(p.left) || !credible(p.right) || !matchesDock(profile,span,p.right.y-p.left.y)) {
        samples.count = 0;
        return false;
    }
    if (!samples.count || time <= samples.last || time - samples.last > 100000000 ||
        distance(p.left, samples.anchor.left) > 0.015 || distance(p.right, samples.anchor.right) > 0.015) {
        samples = (Samples){.first = time, .anchor = p};
    }
    samples.last = time;
    samples.count++;
    Point hands[2] = {p.left, p.right};
    for (int i = 0; i < 2; i++) {
        samples.sum[i][0] += hands[i].x;
        samples.sum[i][1] += hands[i].y;
        samples.sum[i][2] += hands[i].z;
    }
    if (time - samples.first < 300000000 || samples.count < 12)
        return false;
    double *a = samples.sum[0], *b = samples.sum[1];
    double n=samples.count;
    Vec l={a[0]/n,a[1]/n,a[2]/n}, r={b[0]/n,b[1]/n,b[2]/n}, lo,ro;
    if(!solveDock(profile,l,r,&lo,&ro)) return false;
    out->left=(Point){(float)lo.x,(float)lo.y,(float)lo.z};
    out->right=(Point){(float)ro.x,(float)ro.y,(float)ro.z};
    return true;
}

static XrResult XRAPI_CALL onAction(XrActionSet set, const XrActionCreateInfo *info, XrAction *action) {
    XrResult rc = createAction(set, info, action);
    if (rc == XR_SUCCESS) {
        if (info->actionType==XR_ACTION_TYPE_POSE_INPUT && !strcmp(info->actionName, "user_hand_left_input_grip_pose"))
            left = *action;
        if (info->actionType==XR_ACTION_TYPE_POSE_INPUT && !strcmp(info->actionName, "user_hand_right_input_grip_pose"))
            right = *action;
        if (info->actionType==XR_ACTION_TYPE_BOOLEAN_INPUT && !strcmp(info->actionName, "user_hand_left_input_thumbstick_click"))
            stick = *action;
    }
    return rc;
}

static XrResult XRAPI_CALL onSpace(XrSession session, const XrActionSpaceCreateInfo *info, XrSpace *space) {
    XrResult rc = createSpace(session, info, space);
    if (rc == XR_SUCCESS) {
        if (info->action == left)
            leftSpace = *space;
        if (info->action == right)
            rightSpace = *space;

    }
    return rc;
}

static bool tracked(XrSpace space, XrSpace base, XrTime time, Point *p);
static void collect(XrSpace base, XrTime time) {
    if (base != historyBase || time < lastFrame || time-lastFrame > 100000000) count=0;
    if (base == historyBase && time == lastFrame && count) return;
    historyBase=base;
    lastFrame=time;
    Pair p;
    tracking=leftSpace && rightSpace && tracked(leftSpace,base,time,&p.left) && tracked(rightSpace,base,time,&p.right);
    if (!tracking) { count=0; return; }
    history[head].time=time;
    history[head].pair=p;
    head=(head+1)%192;
    if(count<192) count++;
}
static bool settled(XrSpace base,XrTime time,Pair *out) {
    if(!tracking || base!=historyBase || time!=lastFrame) return false;
    samples.count=0;
    bool ok=false;
    for(int j=count;j>0;j--){
        int i=(head+192-j)%192;
        if(time-history[i].time>350000000) continue;
        ok=sample(history[i].time,history[i].pair,out);
    }
    return ok;
}

static const char lostMessage[]="Tracking lost. Alignment cancelled. Wake and dock both controllers, then press the cabinet alignment key or click the left stick to retry.";
static bool expired(XrTime time) { return time<start || time-start>8000000000LL; }

static XrResult XRAPI_CALL onViews(XrSession session, const XrViewLocateInfo *info, XrViewState *state,
                                   uint32_t capacity, uint32_t *count, XrView *output) {
    XrResult rc = views(session, info, state, capacity, count, output);
    if (rc == XR_SUCCESS && capacity) {
        AcquireSRWLockExclusive(&lock);
        if(!leftSpace || !rightSpace || !stick){
            if(++waitingFrames==180)report("Alignment inactive. Expected VPX grip poses or thumbstick action missing. Native tracking continues.");
            ReleaseSRWLockExclusive(&lock);
            return rc;
        }
        if(!announced){report("Ready. Dock both awake controllers; auto-align if enabled, or press the cabinet alignment key.");announced=true;}
        collect(info->space,info->displayTime);
        // One automatic request per OpenXR instance. Never realign during play.
        if(!autoStart || lastFrame<autoStart)autoStart=lastFrame;
        autoRequest=false;
        if(!autoAttempted && !active && profile.automatic){
            Pair candidate;
            if(lastFrame-autoStart>30000000000LL){autoAttempted=true;report("Automatic alignment window expired; press the cabinet alignment key or click left stick to retry.");}
            else if(settled(historyBase,lastFrame,&candidate))autoRequest=true;
        }
        // Latch loss even if VPX skips querying grips on this frame. A newly
        // tracked pair may be in the player's hands rather than the holders.
        if(active && !finished && !tracking)lostTracking=true;
        // VPX queries grips only while its toggle is on. Latch a request through
        // a second tap or a skipped frame. Retry only with a fresh, stable pair.
        resume=false;
        idleFrames=queried || !active ? 0 : idleFrames+1;
        if(active && !queried && finished) {
            active=pendingStop=ready=false;
        } else if(active && !queried) {
            Pair candidate;
            if(lostTracking){
                // The VPX toggle is already off. Never pulse it back on here.
                active=ready=false;
                MessageBeep(MB_ICONWARNING);
                report(lostMessage);
            } else if(expired(lastFrame)) {
                active=ready=false;
                MessageBeep(MB_ICONWARNING);
                report("Timed out while waiting for both grips. Previous position retained.");

            } else if(idleFrames>=3 && lastFrame>=retryAt && resumes<4 && settled(historyBase,lastFrame,&candidate)) {
                resume=true;
            }
        } else if(active && finished && !pendingStop && !releaseButton && stopRetries<12 && GetTickCount64()>stopAfter+450) {
            // A cabinet button held across the stop pulse masks its rising edge.
            pendingStop=true;
            stopRetries++;
            stopAfter=GetTickCount64();
            if(!warned){report("Release the alignment button. Waiting for VPX to finish.");warned=true;}
        }
        queried = false;
        ReleaseSRWLockExclusive(&lock);
    }
    return rc;
}

static bool tracked(XrSpace space, XrSpace base, XrTime time, Point *p) {
    XrSpaceLocation loc = {XR_TYPE_SPACE_LOCATION};
    const XrSpaceLocationFlags required =
        XR_SPACE_LOCATION_POSITION_VALID_BIT | XR_SPACE_LOCATION_POSITION_TRACKED_BIT;
    if (locate(space, base, time, &loc) != XR_SUCCESS || (loc.locationFlags & required) != required)
        return false;
    *p = loc.pose.position;
    return true;
}

static void finish(const char *message) {
    finished = pendingStop = true;
    stopRetries=0;
    warned = false;
    stopAfter = GetTickCount64() + 120;
    report(message);
}

static XrResult XRAPI_CALL onLocate(XrSpace space, XrSpace base, XrTime time, XrSpaceLocation *out) {
    if (!leftSpace || !rightSpace || !stick || (space != leftSpace && space != rightSpace))
        return locate(space, base, time, out);
    AcquireSRWLockExclusive(&lock);
    queried = true;
    resume = false;
    out->locationFlags = 0;
    if (!active) {
        active = true;
        finished = ready = false;
        resumes=0;
        retryAt=time+100000000;
        autoAttempted=true;autoRequest=false;
        start = time;
        lostTracking=!tracking;
        report("Sampling. Keep both controllers still and visible.");
        if(tracking && count){
            Pair raw=history[(head+191)%192].pair;
            char diagnostic[180];
            snprintf(diagnostic,sizeof diagnostic,"Measured horizontal grip separation %.2f cm; right-minus-left height %.2f cm.",100*hypot(raw.right.x-raw.left.x,raw.right.z-raw.left.z),100*(raw.right.y-raw.left.y));
            report(diagnostic);
        }
        if (!readProfile())
            finish("Invalid profile. Save the measurements again and retry.");

    }
    if(!finished && lostTracking){
        ready=false;
        MessageBeep(MB_ICONWARNING);
        finish(lostMessage);
    }
    if (!finished && space == leftSpace) {
        ready = false;
        if (expired(time)) {
            MessageBeep(MB_ICONWARNING);
            finish("Timed out. Keep both controllers seated in the configured dock. Previous position retained.");
        }
        if(!finished && settled(base,time,&result)) {
            ready = true;
            pairTime = time;
            pairBase = base;
            out->pose.position = result.left;
            out->locationFlags = XR_SPACE_LOCATION_POSITION_VALID_BIT;
        }
    } else if (!finished && ready && space == rightSpace && time == pairTime && base == pairBase) {
        out->pose.position = result.right;
        out->locationFlags = XR_SPACE_LOCATION_POSITION_VALID_BIT;
        ready = false;
        char message[220];
        snprintf(message, sizeof message,
                 "Locked. Width %.1f cm, height %.1f cm, measured grip spacing %.1f cm (%d samples).",
                 profile.width * 100, result.left.y * 100,
                 distance(samples.anchor.left, samples.anchor.right) * 100, samples.count);
        finish(message);
        MessageBeep(MB_OK);
    }
    ReleaseSRWLockExclusive(&lock);
    return XR_SUCCESS;
}

// End VPX's toggle via its reserved in-game OpenXR action after the complete pair.
// Wait for physical release. This never sends a Windows keyboard or gamepad event.
static XrResult XRAPI_CALL onButton(XrSession session, const XrActionStateGetInfo *info,
                                    XrActionStateBoolean *state) {
    XrResult rc = button(session, info, state);
    if (rc != XR_SUCCESS || info->action != stick)
        return rc;
    AcquireSRWLockExclusive(&lock);
    if (releaseButton) {
        state->isActive = state->changedSinceLastSync = XR_TRUE;
        state->currentState = XR_FALSE;
        releaseButton = false;
    } else if ((autoRequest || resume || (pendingStop && GetTickCount64() >= stopAfter)) &&
               !state->currentState && !state->changedSinceLastSync) {
        state->isActive = state->changedSinceLastSync = state->currentState = XR_TRUE;
        if(autoRequest){autoRequest=false;autoAttempted=true;report("Automatic alignment requested.");}
        if(resume){
            resumes++;
            retryAt=lastFrame+400000000;
            report("Resuming interrupted alignment with both grips tracked.");
            resume=false;
        }
        pendingStop = false;
        releaseButton = true;
    }
    ReleaseSRWLockExclusive(&lock);
    return rc;
}

static XrResult XRAPI_CALL onDestroy(XrInstance instance) {
    XrResult rc = destroy(instance);
    left = right = stick = XR_NULL_HANDLE;
    leftSpace = rightSpace = XR_NULL_HANDLE;
    active = queried = finished = pendingStop = releaseButton = ready = false;
    count=head=0; historyBase=XR_NULL_HANDLE; lastFrame=0;
    tracking=resume=false;
    autoRequest=autoAttempted=false;autoStart=0;
    return rc;
}

static XrResult XRAPI_CALL getProc(XrInstance instance, const char *name, PFN_xrVoidFunction *fn) {
    XrResult rc = nextProc(instance, name, fn);
    if (rc != XR_SUCCESS || passthrough)
        return rc;
#define ROUTE(api, handler)                                                                                  \
    if (!strcmp(name, #api))                                                                                 \
    *fn = (PFN_xrVoidFunction)handler
    ROUTE(xrCreateAction, onAction);
    ROUTE(xrCreateActionSpace, onSpace);
    ROUTE(xrLocateSpace, onLocate);
    ROUTE(xrLocateViews, onViews);
    ROUTE(xrGetActionStateBoolean, onButton);
    ROUTE(xrDestroyInstance, onDestroy);
    ROUTE(xrGetInstanceProcAddr, getProc);
    return rc;
}

static XrResult XRAPI_CALL createInstance(const XrInstanceCreateInfo *info, const XrApiLayerCreateInfo *chain,
                                          XrInstance *instance) {
    wchar_t trial[2]={0};
    bool opted=GetEnvironmentVariableW(L"SMARTALIGN_TRIAL",trial,2)==1 && trial[0]==L'1';
    DWORD n=GetEnvironmentVariableW(L"SMARTALIGN_LOG",logPath,32768);
    bool logging=n && n<32768;
    n=GetEnvironmentVariableW(L"SMARTALIGN_PROFILE",profilePath,32768);
    bool compatible=!strcmp(info->applicationInfo.applicationName,"Visual Pinball X") &&
        (info->applicationInfo.applicationVersion==0x1081 || (opted && info->applicationInfo.applicationVersion>0x1081));
    bool configured=n && n<32768 && readProfile();
    passthrough=true;announced=false;waitingFrames=0;
    autoRequest=autoAttempted=false;autoStart=0;
    XrApiLayerCreateInfo next = *chain;
    next.nextInfo = chain->nextInfo->next;
    nextProc = chain->nextInfo->nextGetInstanceProcAddr;
    XrResult rc = chain->nextInfo->nextCreateApiLayerInstance(info, &next, instance);
    if (rc != XR_SUCCESS)
        return rc;
    if(!logging || !compatible || !configured){
        if(logging)report(!compatible?"Alignment skipped. Unrecognized OpenXR application or version. Native tracking continues.":
            "Alignment skipped. Missing or invalid cabinet profile. Save alignment again.");
        return XR_SUCCESS;
    }
#define LOAD(api, target)                                                                                    \
    if (nextProc(*instance, #api, (PFN_xrVoidFunction *)&target) != XR_SUCCESS || !target)                   \
    goto failed
    LOAD(xrDestroyInstance, destroy);
    LOAD(xrCreateAction, createAction);
    LOAD(xrCreateActionSpace, createSpace);
    LOAD(xrLocateSpace, locate);
    LOAD(xrLocateViews, views);
    LOAD(xrGetActionStateBoolean, button);
    passthrough=false;
    report("OpenXR connected. Waiting for VPX grip actions.");
    return XR_SUCCESS;
failed:
    report("Alignment skipped. Required OpenXR functions unavailable. Native tracking continues.");
    return XR_SUCCESS;
}

__declspec(dllexport) XrResult XRAPI_CALL xrNegotiateLoaderApiLayerInterface(
    const XrNegotiateLoaderInfo *loader, const char *name, XrNegotiateApiLayerRequest *request) {
    if (!loader || !request || !name || strcmp(name, "XR_APILAYER_LOCAL_smart_align") ||
        loader->minInterfaceVersion > 1 || loader->maxInterfaceVersion < 1 ||
        loader->maxApiVersion < XR_MAKE_VERSION(1, 0, 0) || request->structSize < sizeof *request)
        return XR_ERROR_INITIALIZATION_FAILED;
    request->layerInterfaceVersion = 1;
    request->layerApiVersion = XR_MAKE_VERSION(1, 0, 0);
    request->getInstanceProcAddr = getProc;
    request->createApiLayerInstance = createInstance;
    return XR_SUCCESS;
}
