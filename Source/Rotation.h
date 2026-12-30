#pragma once
#include <cmath>
#include <complex>

namespace ba {
// Flat magnitude at every frequency. A single stable all-pass section per
// channel has a 180 degree turn at its centre. A centre of 0 means bypass.
// Use the same coefficients to score candidates and render the chosen one.
struct Rotation {
    double a1=0,a2=0;
    float hz=0;
    void prepare(double sr,float centre) {
        hz=centre;
        if(hz<=0)return;
        const double k=std::tan(3.141592653589793*hz/sr),d=k/1.05;
        const double scale=1./(1.+d+k*k);
        a1=2.*(k*k-1.)*scale;
        a2=(1.-d+k*k)*scale;
    }
    std::complex<double> response(double radians) const {
        if(hz<=0)return 1.;
        auto z=std::polar(1.,-radians);
        return (a2+a1*z+z*z)/(1.+a1*z+a2*z*z);
    }
    struct State {
        double s1=0,s2=0;
        float step(const Rotation& c,float in) {
            const double x=in;
            double y=c.a2*x+s1;
            s1=c.a1*(x-y)+s2;
            s2=x-c.a2*y;
            return float(y);
        }
    };
};
}
