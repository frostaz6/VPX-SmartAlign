#ifndef SMARTALIGN_GEOMETRY_H
#define SMARTALIGN_GEOMETRY_H
#include <math.h>
#include <stdbool.h>
typedef struct { double x,y,z; } Vec;
typedef struct {
    double width,right,forward,up,yaw,span,dy;
    int automatic;
} Profile;
static bool validProfile(Profile p) {
    return p.width>=.25 && p.width<=1.5 && fabs(p.right)<=3 &&
        fabs(p.forward)<=3 && fabs(p.up)<=2 && fabs(p.yaw)<=180 &&
        p.span>=.04 && p.span<=1.5 && fabs(p.dy)<=1 &&
        (p.automatic==0 || p.automatic==1);
}
static bool matchesDock(Profile p,double span,double dy) {
    // Tolerances are deliberately tighter for short docks.
    return fabs(span-p.span)<=fmin(.025,p.span*.2) && fabs(dy-p.dy)<=.025;
}
// Coordinates are in OpenXR metres. Y is up. Positive yaw rotates the
// left-to-right dock baseline towards +Z when starting from +X.
// Positive forward points away from the player (-Z in cabinet coordinates).
static bool solveDock(Profile p,Vec l,Vec r,Vec *lo,Vec *ro) {
    if(!validProfile(p) || !isfinite(l.x) || !isfinite(l.y) || !isfinite(l.z) ||
        !isfinite(r.x) || !isfinite(r.y) || !isfinite(r.z)) return false;
    double dx=r.x-l.x,dz=r.z-l.z,span=hypot(dx,dz);
    if(span<.03 || !matchesDock(p,span,r.y-l.y))return false;
    double theta=p.yaw*0.017453292519943295;
    double x=(dx*cos(theta)-dz*sin(theta))/span;
    double z=(dx*sin(theta)+dz*cos(theta))/span;
    Vec c={(l.x+r.x)*.5+p.right*x+p.forward*z,
           (l.y+r.y)*.5+p.up,
           (l.z+r.z)*.5+p.right*z-p.forward*x};
    double half=p.width*.5;
    *lo=(Vec){c.x-half*x,c.y,c.z-half*z};
    *ro=(Vec){c.x+half*x,c.y,c.z+half*z};
    return true;
}
#endif
