#include "geometry.h"
#include <stdio.h>
#include <stdlib.h>
static void check(int ok,const char *what){if(!ok){fprintf(stderr,"FAIL: %s\n",what);exit(1);}}
static int near(double a,double b){return fabs(a-b)<1e-8;}
int main(void){
    Profile p={.65,-.25,-1,.15,90,.12,.04,1};
    for(int i=0;i<360;i+=5){
        double a=i*.017453292519943295,c=cos(a),s=sin(a);
        Vec l={1-.06*c,.8,2-.06*s},r={1+.06*c,.84,2+.06*s},lo,ro;
        check(solveDock(p,l,r,&lo,&ro),"valid dock");
        check(near(hypot(ro.x-lo.x,ro.z-lo.z),.65),"width");
        check(near(lo.y,.97)&&near(ro.y,.97),"height");
        check(near(ro.x-lo.x,-.65*s)&&near(ro.z-lo.z,.65*c),"yaw");
        check(near((lo.x+ro.x)/2,1+.25*s-c),"right/forward X");
        check(near((lo.z+ro.z)/2,2-.25*c-s),"right/forward Z");
        r.x+=.2*c;r.z+=.2*s;check(!solveDock(p,l,r,&lo,&ro),"wrong spacing");
    }
    Vec l={0,0,0},r={.12,0,0},a,b;
    check(!solveDock(p,l,r,&a,&b),"wrong vertical difference");
    p.dy=0;p.width=NAN;check(!solveDock(p,l,r,&a,&b),"invalid profile");
    puts("PASS: 72 headings, fixed width, yaw, height, offsets and invalid poses");
    return 0;
}
