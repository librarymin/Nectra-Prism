#define PRISM_EXPORT_TRAINING
// Offline feature exporter for the two frozen estimators, one 65-bin power frame per row.
#include "Restore.h"
#include <cstdio>
int main(){
    Desk d;d.wide=prism_cpu::wide();float e[65],m[32];
    while(std::fread(e,sizeof(float),65,stdin)==65){
        d.infer(e,m,true);if(std::fwrite(d.observation,sizeof(float),256,stdout)!=256)return 1;
    }
}
