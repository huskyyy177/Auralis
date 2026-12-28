#pragma once
#include "../host/InferenceChannel.h"
#include "Audio.h"
#include <onnx/onnxruntime_cxx_api.h>

namespace audio {
// The worker owns a QProcess on the single inference thread. Pipe payloads are
// typed tensor buffers, never Qt data streams or deserialized objects.
class GpuSession {
    QProcess child;
    QByteArray diagnostics;
    int peakUsed=0;
    QElapsedTimer clock;
    [[noreturn]] void stop(const QString &reason) {
        diagnostics+=child.readAllStandardError();
        if(child.state()!=QProcess::NotRunning){child.kill();child.waitForFinished(2000);}
        auto why=reason;
        if(!diagnostics.isEmpty())why+=" · "+QString::fromUtf8(diagnostics.right(600)).simplified();
        throw std::runtime_error(why.left(1100).toStdString());
    }
    void read(void *ptr,size_t bytes,const JobPtr &job) {
        auto dst=static_cast<char*>(ptr);
        while(bytes) {
            if(job && job->stop())stop("Cancelled");
            auto n=child.read(dst,qint64(bytes));
            if(n>0){dst+=n;bytes-=n;continue;}
            if(child.state()==QProcess::NotRunning || n<0)stop("GPU worker stopped: "+QString::number(child.exitCode()));
            if(clock.elapsed()>240000)stop("GPU operation timed out");
            child.waitForReadyRead(45);
            diagnostics=(diagnostics+child.readAllStandardError()).right(2048);
        }
    }
    void write(const void *src,size_t bytes) {
        if(child.write(static_cast<const char*>(src),qint64(bytes))!=qint64(bytes))stop("GPU input failed");
    }
    gpuwire::Result reply(const JobPtr &job) {
        gpuwire::Result result;
        read(&result,sizeof result,job);
        if(result.protocol!=gpuwire::version)stop("GPU protocol mismatch");
        if(result.outputs<0)stop(QString::fromUtf8(result.message,strnlen(result.message,sizeof result.message)));
        peakUsed=std::max(peakUsed,int(result.peakMiB));
        return result;
    }
public:
    GpuSession(bool cuda,const QString &file,int adapter,int budget,int frames,const JobPtr &job) {
        child.setCreateProcessArgumentsModifier([](QProcess::CreateProcessArguments *args){args->flags|=CREATE_NO_WINDOW;});
        clock.start();
        child.start(QCoreApplication::applicationDirPath()+"/AuralisGpu.exe",
                    {cuda?"cuda":"dml",file,QString::number(adapter),QString::number(budget),QString::number(frames)});
        if(!child.waitForStarted(10000))stop(child.errorString());
        if(reply(job).outputs)stop("GPU session handshake failed");
    }
    ~GpuSession() {
        if(child.state()!=QProcess::NotRunning) {
            child.closeWriteChannel();
            if(!child.waitForFinished(2500)){child.kill();child.waitForFinished(2000);}
        }
    }
    int peakMiB() const {return peakUsed;}
    std::vector<Ort::Value> run(const char *const *names,const Ort::Value *in,int count,
                                const char *const *outputs,int total,const JobPtr &job) {
        using namespace gpuwire;
        if(count<1 || total<1 || count>countLimit || total>countLimit)stop("GPU tensor count");
        clock.restart();
        Call command;command.inputs=count;command.outputs=total;
        uint64_t bytes=0;
        for(int i=0;i<count;++i) {
            auto info=in[i].GetTensorTypeAndShapeInfo();
            auto shape=info.GetShape();
            auto &t=command.in[i];
            auto size=in[i].GetTensorSizeInBytes();
            if(!size || size>maxBytes || (bytes+=size)>maxBytes || shape.size()>rankLimit)stop("GPU input size");
            t.rank=int(shape.size());t.type=info.GetElementType();t.bytes=uint32_t(size);
            std::copy(shape.begin(),shape.end(),t.shape);
            strncpy_s(t.name,names[i],_TRUNCATE);
        }
        for(int i=0;i<total;++i)strncpy_s(command.out[i].name,outputs[i],_TRUNCATE);
        write(&command,sizeof command);
        for(int i=0;i<count;++i)write(in[i].GetTensorRawData(),command.in[i].bytes);
        auto result=reply(job);
        if(result.outputs!=total)stop("GPU output count");
        std::vector<Ort::Value> values;
        Ort::AllocatorWithDefaultOptions allocator;
        bytes=0;
        for(int i=0;i<total;++i) {
            const auto &t=result.out[i];
            if(t.type!=ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT || t.rank<0 || t.rank>rankLimit || (bytes+=t.bytes)>maxBytes)stop("GPU response header");
            uint64_t expected=sizeof(float);
            for(int j=0;j<t.rank;++j) {
                if(t.shape[j]<1 || t.shape[j]>maxBytes || (expected*=t.shape[j])>maxBytes)stop("GPU response dimensions");
            }
            if(expected!=t.bytes)stop("GPU response length");
            auto v=Ort::Value::CreateTensor<float>(allocator,t.shape,t.rank);
            read(v.GetTensorMutableRawData(),t.bytes,job);
            values.push_back(std::move(v));
        }
        return values;
    }
};
}
