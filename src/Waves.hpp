#pragma once
#define ACCELERATE_NEW_LAPACK
#include <Accelerate/Accelerate.h>
#include "Scene.hpp"

// Inverse Hankel transform of the free-surface response to a short Gaussian
// pressure pulse. Frequency follows the deep water gravity-capillary law.
// Both surface elevation and its radial derivative are integrated directly.
// The resulting time-radius table can be instanced for all five skips.
struct WakeTable {
    static constexpr int bins=768, width=3072, height=1536;
    std::vector<float2> profile;
    WakeTable():profile(width*height){
        std::vector<float> modes(height*bins),bessel(bins*width*2);
        for(int i=0;i<bins;i++) {
            double k=(i+.5)*.5;
            double omega=sqrt(9.81*k+.000073*k*k*k);
            double impulse=-k*k*exp(-.5*.026*.026*k*k)/omega/245000.;
            for(int j=0;j<height;j++) {
                double t=6.*j/(height-1.);
                modes[j*bins+i]=impulse*sin(1.47*t*omega)*exp(-t*(.000038*k*k+.074));
            }
            float* row=&bessel[2*i*width];
            for(int j=0;j<width;j++) {
                double kr=k*3.5*j/(width-1.);
                row[j*2]=j0(kr);
                row[j*2+1]=-k*j1(kr);
            }
        }
        cblas_sgemm(CblasRowMajor,CblasNoTrans,CblasNoTrans,height,width*2,bins,
            1.f,modes.data(),bins,bessel.data(),width*2,0.f,reinterpret_cast<float*>(profile.data()),width*2);
    }
};
