#import <Metal/Metal.h>
#import <Foundation/Foundation.h>
#include "Vapor.hpp"
#include "Waves.hpp"
#include "Spray.hpp"
#include "Shore.hpp"
#include <chrono>
#include <filesystem>
#include <stdexcept>
#include <string>

using Texture=id<MTLTexture>;
using Buffer=id<MTLBuffer>;
using Compute=id<MTLComputePipelineState>;
using Raster=id<MTLRenderPipelineState>;
using Command=id<MTLCommandBuffer>;
using Clock=std::chrono::steady_clock;

struct Options {
    int width=1280, first=0, frames=1, spp=3, fps=24;
    double start=0;
    float shutter=.5f;
    std::string library="build/film.metallib";
    int height() const {return width*9/16;}
    Options(int argc,char** argv){
        for(int i=1;i<argc;i++){
            std::string key=argv[i];
            if (i+1==argc) throw std::invalid_argument("missing value for "+key);
            std::string v=argv[++i];
            if(key=="--width")width=std::stoi(v);
            else if(key=="--first")first=std::stoi(v);
            else if(key=="--time")start=std::stod(v);
            else if(key=="--frames")frames=std::stoi(v);
            else if(key=="--spp")spp=std::stoi(v);
            else if(key=="--fps")fps=std::stoi(v);
            else if(key=="--shutter")shutter=std::stof(v);
            else if(key=="--library")library=v;
            else throw std::invalid_argument("unknown option "+key);
        }
        if(width<320||width>7680||width%32||frames<1||fps<1||spp<1||first<0||shutter<0||shutter>1)
            throw std::invalid_argument("invalid frame or sampling parameters");
    }
};

inline void check(NSError* error){
    if(error) throw std::runtime_error(error.localizedDescription.UTF8String);
}
struct Renderer {
    id<MTLDevice> device;
    id<MTLCommandQueue> queue;
    id<MTLLibrary> library;
    Texture sky,medium,accumulated,encoded,bank;
    Texture pyramid[9],diffraction,streaks;
    Compute anamorphic,streak;
    Texture density,light,lut,wake,foam;
    Compute shapeWater,packWater;
    Spray spray;
    Buffer grid;
    Compute deposit,convertGrid,illuminate,makeNoise;
    std::vector<Wisp> motes;
    Raster skyBase,sparks;
    Compute mist,integrate,average,reduce,diffuse,print;
    std::vector<Stroke> lines;
    std::vector<Plume> plumes;
    Display display;
    const Options opt;
    Texture image(int w,int h,MTLPixelFormat fmt=MTLPixelFormatRGBA16Float,bool readable=false,bool render=false){
        auto t=[MTLTextureDescriptor texture2DDescriptorWithPixelFormat:fmt width:w height:h mipmapped:NO];
        t.usage=MTLTextureUsageShaderWrite|MTLTextureUsageShaderRead;
        if(render)t.usage|=MTLTextureUsageRenderTarget;
        t.storageMode=readable?MTLStorageModeShared:MTLStorageModePrivate;
        Texture result=[device newTextureWithDescriptor:t];
        if(!result)throw std::runtime_error("texture allocation failed");
        return result;
    }
    Compute pipeline(NSString* name){
        NSError* error=nil;
        id<MTLFunction> fn=[library newFunctionWithName:name];
        if(!fn)throw std::runtime_error("missing kernel");
        Compute cs=[device newComputePipelineStateWithFunction:fn error:&error];
        check(error);return cs;
    }
    Raster graphics(NSString* vertex,NSString* fragment,bool add){
        MTLRenderPipelineDescriptor* descriptor=[MTLRenderPipelineDescriptor new];
        descriptor.vertexFunction=[library newFunctionWithName:vertex];
        descriptor.fragmentFunction=[library newFunctionWithName:fragment];
        auto attachment=descriptor.colorAttachments[0];
        attachment.pixelFormat=MTLPixelFormatRGBA16Float;
        if(add){
            attachment.blendingEnabled=YES;
            attachment.sourceRGBBlendFactor=MTLBlendFactorOne;
            attachment.destinationRGBBlendFactor=MTLBlendFactorOne;
        }
        NSError* error=nil;
        Raster result=[device newRenderPipelineStateWithDescriptor:descriptor error:&error];
        check(error);return result;
    }
    void submit(Command cmd) {
        [cmd commit];
        [cmd waitUntilCompleted];
        check(cmd.error);
    }
    Texture volume(int x,int y,int z,MTLPixelFormat fmt){
        auto t=[MTLTextureDescriptor new];
        t.textureType=MTLTextureType3D;
        t.pixelFormat=fmt;
        t.width=x;t.height=y;t.depth=z;
        t.usage=MTLTextureUsageShaderRead|MTLTextureUsageShaderWrite;
        t.storageMode=MTLStorageModePrivate;
        return [device newTextureWithDescriptor:t];
    }
    void airspace(){
        deposit=pipeline(@"deposit");convertGrid=pipeline(@"convertGrid");
        illuminate=pipeline(@"illuminate");makeNoise=pipeline(@"makeNoise");
        grid=[device newBufferWithLength:4*nx*ny*nz options:MTLResourceStorageModePrivate];
        density=volume(nx,ny,nz,MTLPixelFormatR16Float);
        light=volume(nx/4,ny/4,nz/4,MTLPixelFormatRGBA16Float);
        shapeWater=pipeline(@"shapeWater");packWater=pipeline(@"packWater");
        foam=volume(sx*4,sy,sz,MTLPixelFormatR16Float);
        lut=volume(128,128,128,MTLPixelFormatRGBA8Unorm);
        Command cmd=[queue commandBuffer];
        auto c=[cmd computeCommandEncoder];
        [c setComputePipelineState:makeNoise];
        [c setTexture:lut atIndex:0];
        [c dispatchThreads:MTLSizeMake(128,128,128) threadsPerThreadgroup:MTLSizeMake(8,8,4)];
        [c endEncoding];submit(cmd);
    }
    void traceAir(Command cmd,const Frame& f,Buffer haze){
        vapor(display,f.pose.w,motes);
        auto b=[cmd blitCommandEncoder];
        [b fillBuffer:grid range:NSMakeRange(0,grid.length) value:0];
        [b endEncoding];
        auto c=[cmd computeCommandEncoder];
        [c setBuffer:grid offset:0 atIndex:0];
        if(!motes.empty()){
            Buffer motebuf=[device newBufferWithBytes:motes.data() length:motes.size()*sizeof(Wisp) options:MTLResourceStorageModeShared];
            [c setBuffer:motebuf offset:0 atIndex:1];
            [c setComputePipelineState:deposit];
            [c dispatchThreads:MTLSizeMake(32,motes.size(),1) threadsPerThreadgroup:MTLSizeMake(32,4,1)];
        }
        [c setTexture:density atIndex:0];
        [c setComputePipelineState:convertGrid];
        [c dispatchThreads:MTLSizeMake(nx,ny,nz) threadsPerThreadgroup:MTLSizeMake(8,8,4)];
        [c setBytes:&f length:sizeof f atIndex:0];
        [c setBuffer:haze offset:0 atIndex:1];
        [c setTexture:light atIndex:0];
        [c setTexture:density atIndex:1];
        [c setComputePipelineState:illuminate];
        [c dispatchThreads:MTLSizeMake(nx/4,ny/4,nz/4) threadsPerThreadgroup:MTLSizeMake(8,8,4)];
        [c endEncoding];
        run(cmd,mist,f,medium,{medium,density,light,lut},haze);
    }
    void splash(Command cmd,Frame& f){
        spray.evaluate(f);
        f.counts.y=spray.beads.size();
        if(!f.counts.y)return;
        static_assert(4*sx*sy*sz<=nx*ny*nz);
        auto b=[cmd blitCommandEncoder];
        [b fillBuffer:grid range:NSMakeRange(0,4*sx*sy*sz*4) value:0];
        [b endEncoding];
        auto c=[cmd computeCommandEncoder];
        [c setBuffer:grid offset:0 atIndex:0];
        Buffer spraybuf=[device newBufferWithBytes:spray.beads.data() length:spray.beads.size()*sizeof(Wisp) options:MTLResourceStorageModeShared];
        [c setBuffer:spraybuf offset:0 atIndex:1];
        [c setComputePipelineState:shapeWater];
        [c dispatchThreads:MTLSizeMake(32,spray.beads.size(),1) threadsPerThreadgroup:MTLSizeMake(32,4,1)];
        [c setTexture:foam atIndex:0];
        [c setComputePipelineState:packWater];
        [c dispatchThreads:MTLSizeMake(sx*4,sy,sz) threadsPerThreadgroup:MTLSizeMake(8,8,4)];
        [c endEncoding];
    }
    void ripples(){
        WakeTable tab;
        constexpr int w=WakeTable::width,h=WakeTable::height;
        wake=image(w,h,MTLPixelFormatRG16Float,true);
        std::vector<__fp16> pixels(w*h*2);
        for(int i=0;i<w*h;i++){
            pixels[2*i]=tab.profile[i].x;pixels[2*i+1]=tab.profile[i].y;
        }
        [wake replaceRegion:MTLRegionMake2D(0,0,w,h) mipmapLevel:0 withBytes:pixels.data() bytesPerRow:w*4];
    }
    void shore(){
        int width=16384,height=1024;
        std::vector<float> pixels(width*height*4);
        makeShore(pixels.data(),width,height);
        auto desc=[MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatRGBA16Float width:width height:height mipmapped:YES];
        desc.storageMode=MTLStorageModeShared;
        desc.usage=MTLTextureUsageShaderRead;
        bank=[device newTextureWithDescriptor:desc];
        std::vector<__fp16> texels(pixels.size());
        for(size_t i=0;i<texels.size();i++)texels[i]=pixels[i];
        [bank replaceRegion:MTLRegionMake2D(0,0,width,height) mipmapLevel:0 withBytes:texels.data() bytesPerRow:8*width];
        Command cmd=[queue commandBuffer];
        auto blit=[cmd blitCommandEncoder];
        [blit generateMipmapsForTexture:bank];
        [blit endEncoding];
        submit(cmd);
    }
    explicit Renderer(const Options& cfg):opt(cfg){
        device=MTLCreateSystemDefaultDevice();
        if (!device) throw std::runtime_error("Metal device required");
        queue=[device newCommandQueue];
        NSError* error=nil;
        library=[device newLibraryWithURL:[NSURL fileURLWithPath:@(opt.library.c_str())] error:&error];
        check(error);
        const int w=opt.width,h=opt.height();
        const int sw=std::ceil(w*guard),sh=std::ceil(h*guard);
        sky=image(sw,sh,MTLPixelFormatRGBA16Float,false,true);
        medium=image(sw/2,sh/2);
        accumulated=image(w,h,MTLPixelFormatRGBA32Float);
        encoded=image(w,h,MTLPixelFormatRGBA16Unorm,true);
        for(int i=0;i<9;i++)pyramid[i]=image(std::max(1,w>>i),std::max(1,h>>i));
        diffraction=image(w/2,h/2);streaks=image(w/2,h/2);
        anamorphic=pipeline(@"anamorphic");streak=pipeline(@"streak");
        mist=pipeline(@"mist");integrate=pipeline(@"integrate");average=pipeline(@"average");
        print=pipeline(@"printFilm");reduce=pipeline(@"reduce");diffuse=pipeline(@"diffuse");
        skyBase=graphics(@"backdropVertex",@"backdrop",false);
        sparks=graphics(@"sparkVertex",@"spark",true);
        shore();airspace();ripples();
        fprintf(stderr,"%s • %dx%d • %d samples • %d frames\n",device.name.UTF8String,w,h,opt.spp,opt.frames);
    }
    void run(Command cmd,Compute cs,const Frame& f,Texture out,std::initializer_list<Texture> textures,Buffer auxiliary=nil){
        auto c=[cmd computeCommandEncoder];
        [c setComputePipelineState:cs];
        [c setBytes:&f length:sizeof f atIndex:0];
        if(auxiliary)[c setBuffer:auxiliary offset:0 atIndex:1];
        int i=0;
        for(Texture texture:textures)[c setTexture:texture atIndex:i++];
        [c dispatchThreads:MTLSizeMake(out.width,out.height,1) threadsPerThreadgroup:MTLSizeMake(16,16,1)];
        [c endEncoding];
    }
    void heavens(Command cmd,const Frame& f){
        Buffer haze=[device newBufferWithBytes:plumes.data() length:sizeof(Plume)*plumes.size() options:MTLResourceStorageModeShared];
        traceAir(cmd,f,haze);
        auto rp=[MTLRenderPassDescriptor renderPassDescriptor];
        rp.colorAttachments[0].texture=sky;
        rp.colorAttachments[0].loadAction=MTLLoadActionDontCare;
        rp.colorAttachments[0].storeAction=MTLStoreActionStore;
        auto r=[cmd renderCommandEncoderWithDescriptor:rp];
        [r setRenderPipelineState:skyBase];
        [r setFragmentTexture:medium atIndex:0];
        [r setFragmentTexture:lut atIndex:1];
        [r setFragmentBytes:&f length:sizeof f atIndex:0];
        [r drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:3];
        if(!lines.empty()){
            Buffer data=[device newBufferWithBytes:lines.data() length:lines.size()*sizeof(Stroke) options:MTLResourceStorageModeShared];
            [r setRenderPipelineState:sparks];
            [r setVertexBytes:&f length:sizeof(f) atIndex:0];
            [r setVertexBuffer:data offset:0 atIndex:1];
            [r drawPrimitives:MTLPrimitiveTypeTriangleStrip vertexStart:0 vertexCount:4 instanceCount:lines.size()];
        }
        [r endEncoding];
    }
    void render(int index,uint16_t* output){
        const int w=opt.width,h=opt.height();
        double time=opt.start+double(index)/opt.fps;
        auto tick=Clock::now();
        for(int i=0;i<opt.spp;i++) @autoreleasepool {
            uint32_t seed=index*912383u+i*103581u;
            Random rng{seed};
            // Shorten the exposure while tracking the fast pebble.
            double shutter=opt.shutter/opt.fps*(1-.46f*smooth(10.73f,11.19f,time)*smooth(13.96f,13.21f,time));
            double offset=opt.spp==1?0.0:((i+rng.r(.21f,.79f))/opt.spp-.5);
            Frame frame=camera(time+offset*shutter,w,h,i,opt.spp,shutter,rng.bits());
            display.evaluate(frame.pose.w,lines,plumes);
            frame.counts.x=plumes.size();
            if(plumes.empty())plumes.push_back({});
            Command cmd=[queue commandBuffer];
            heavens(cmd,frame);
            splash(cmd,frame);
            run(cmd,integrate,frame,accumulated,{sky,accumulated,bank,wake,lut,foam});
            if(i+1==opt.spp) {
                run(cmd,average,frame,pyramid[0],{accumulated,pyramid[0]});
                for(int l=1;l<9;l++)run(cmd,reduce,frame,pyramid[l],{pyramid[l-1],pyramid[l]});
                run(cmd,anamorphic,frame,diffraction,{pyramid[1],diffraction});
                run(cmd,streak,frame,streaks,{diffraction,streaks});
                for(int l=7;l>0;l--)run(cmd,diffuse,frame,pyramid[l],{pyramid[l+1],pyramid[l]});
                run(cmd,print,frame,encoded,{pyramid[0],pyramid[1],encoded,streaks});
            }
            submit(cmd);
        }
        [encoded getBytes:output bytesPerRow:w*8 fromRegion:MTLRegionMake2D(0,0,w,h) mipmapLevel:0];
        double sec=std::chrono::duration<double>(Clock::now()-tick).count();
        fprintf(stderr,"frame %04d   t=%.4f   %.3fs   %zu strokes\n",index,time,sec,lines.size());
    }
};
int main(int argc,char** argv) {
    @autoreleasepool {
        try {
            Options opt(argc,argv);
            if(isatty(fileno(stdout)))throw std::invalid_argument("pipe RGBA64LE output to ffmpeg or redirect to a file");
            Renderer renderer(opt);
            std::vector<uint16_t> pixel(opt.width*opt.height()*4);
            for(int i=0;i<opt.frames;i++) {
                renderer.render(i+opt.first,pixel.data());
                if(fwrite(pixel.data(),2,pixel.size(),stdout)!=pixel.size()) throw std::runtime_error("broken output stream");
            }
        } catch(const std::exception& e){fprintf(stderr,"midnight: %s\n",e.what());return 1;}
    }
    return 0;
}
