#include "Studio.h"
#include "Dsd.h"
#include <QtConcurrent>

namespace audio {
namespace {
QString qualityIssue(const Map &r,const Map &a,const Map &b,const QString &key) {
    if(r.contains("error"))return "decode";
    if(!flag(r,"alignmentReliable") || integer(r,"inliers")<3 || number(r,"coverage")<.5 ||
       std::abs(number(r,"alignment"))<.4 || integer(r,"inliers")*2<integer(r,"windowsExamined"))return "alignment";
    if(number(r,"duration")<.95*std::max(number(a,"duration"),number(b,"duration")))return "overlap";
    if(number(r,"rmsA",-180.)<=-110. || number(r,"rmsB",-180.)<=-110.)return "silence";
    if(!r.contains(key) || !std::isfinite(number(r,key)))return "metric";
    return {};
}
void copyMetrics(Map &to,const Map &from,std::initializer_list<const char*> keys) {
    for(auto key:keys)if(from.contains(key))to[key]=from.value(key);
}
}

Map benchmarkVersions(const Map &reference,const List &candidates,const Map &options,const JobPtr &job) {
    if(candidates.isEmpty() || candidates.size()>64)return {{"error","Choose 1 to 64 versions"}};
    const auto key=str(options,"metric","nullDepth");
    const bool higher=key=="nullDepth" || key=="basicOdg" || key=="advancedOdg";
    if(!higher && key!="nmr" && key!="weightedLsd")return {{"error","Unknown ranking metric"}};
    auto config=options;
    config["auto"]=true;
    config["drift"]=str(config,"drift")=="nonlinear"?"nonlinear":"linear";
    config.remove("lufsA");config.remove("lufsB");
    int rate=safeRate(reference);
    for(const auto &candidate:candidates)rate=std::max(rate,safeRate(candidate.toMap()));
    config["referenceRate"]=rate=std::clamp(rate,8000,192000);
#ifndef AURALIS_LITE
    if(!config.contains("peaq"))config["peaq"]="both";
    if((key=="basicOdg" && str(config,"peaq")!="basic") || (key=="advancedOdg" && str(config,"peaq")!="advanced"))config["peaq"]="both";
#endif
    List rows,anchors,bands,changes,clocks;
    std::vector<Map> order;
    for(const auto &item:candidates) {
        if(job->checkpoint())return {};
        const auto candidate=item.toMap();
        const auto id=str(candidate,"id");
        auto data=compareTracks(reference,candidate,config,job);
        if(job->stop())return {};
        auto r=data->results;
        if(!data->error.isEmpty())r["error"]=data->error;
        const auto percept=r.value("perception").toMap();
        copyMetrics(r,percept,{"nmr","weightedLsd","worstTime","maxNmr","aboveMaskPercent"});
#ifndef AURALIS_LITE
        for(auto name:{"peaq","peaqAdvanced"}) {
            auto grade=r.value(name).toMap();
            if(flag(grade,"available"))r[str(grade,"model")+"Odg"]=grade["odg"];
        }
#endif
        const auto reason=qualityIssue(r,reference,candidate,key);
        Map row{{"id",id},{"title",displayName(candidate,false)},{"codec",str(candidate,"codec")},
            {"inputRate",integer(candidate,"rate")},{"eligible",reason.isEmpty()},{"reason",reason}};
        copyMetrics(row,r,{"begin","end","duration","alignment","inliers","windowsExamined","coverage","offsetSamples","correlation",
            "fitErrorSamples","appliedMode","appliedPpm","trendPpm","driftLowPpm","driftHighPpm","clockEvidence","inverted","flipB",
            "gainA","gainB","lufsA","lufsB","match","residual","residualPeakTime","nullDepth","worstTime","nmr","maxNmr",
            "weightedLsd","aboveMaskPercent","basicOdg","advancedOdg","error"});
        // Keep a compact, reusable synchronization map and local evidence.
        for(auto &value:r.value("anchors").toList()) {
            auto entry=value.toMap();entry["id"]=id;anchors.append(entry);
        }
        for(const auto &value:r.value("thirdOctaves").toList()) {
            auto entry=value.toMap();entry["id"]=id;bands.append(entry);
        }
        auto slices=r.value("maskTimeline").toList();
        slices.removeIf([](const QVariant &entry){return !entry.toMap().contains("maxNmr");});
        std::stable_sort(slices.begin(),slices.end(),[](const auto &x,const auto &y){return number(x.toMap(),"maxNmr")>number(y.toMap(),"maxNmr");});
        for(int i=0;i<std::min(5,int(slices.size()));++i) {
            auto entry=slices[i].toMap();entry["id"]=id;changes.append(entry);
        }
        order.emplace_back(std::move(row));
        job->percent=0;++job->finishedItems;
    }
    std::stable_sort(order.begin(),order.end(),[&](const Map &x,const Map &y){
        if(flag(x,"eligible")!=flag(y,"eligible"))return flag(x,"eligible");
        if(!flag(x,"eligible"))return false;
        return higher?number(x,key)>number(y,key):number(x,key)<number(y,key);
    });
    int eligible=0,rank=0;
    double previous=0.;
    const auto refId=str(reference,"id");
    std::vector<std::pair<QString,double>> trends{{refId,0.}};
    for(auto &row:order) {
        if(flag(row,"eligible")) {
            double value=number(row,key);
            ++eligible;
            if(eligible==1 || std::abs(value-previous)>1.e-6)rank=eligible;
            row["rank"]=rank;previous=value;
        }
        if(str(row,"clockEvidence")=="supported") {
            const auto ppm=number(row,"trendPpm");
            for(const auto &[id,other]:trends) {
                clocks.append(Map{{"a",id},{"b",str(row,"id")},{"ppm",(ppm-other)/(1.+other*1.e-6)}});
            }
            trends.emplace_back(str(row,"id"),ppm);
        }
        rows.append(row);
    }
    return {{"reference",Map{{"id",refId},{"title",displayName(reference,false)},{"duration",number(reference,"duration")}}},
        {"rate",rate},{"settings",config},{"metric",key},{"higherIsBetter",higher},{"ranked",eligible},
        {"excluded",int(rows.size())-eligible},{"entries",rows},{"anchors",anchors},{"bands",bands},{"changes",changes},
        {"relativeClocks",clocks},{"method","Each candidate aligned to the same reference rate. Rank requires at least 3 inliers, 50% coverage and inliers, |alignment| >= 0.4, 95% overlap of the longer source and a valid metric. Relative clocks use supported linear trends only."}};
}

void Studio::runBenchmark(QStringList ids,const Map &options) {
    if(blind() || ids.isEmpty())return;
    ids.removeDuplicates();
    if(ids.size()<2 || ids.size()>65){notifyError(trText("请选择参考曲目和 1 至 64 个版本","Choose a reference and 1 to 64 versions"));return;}
    List tracks;
    for(const auto &id:ids) {
        auto row=m_library.entry(id);
        if(!isFile(row) || flag(row,"missing")){notifyError(trText("仅支持有效的本地曲目","Local tracks only"));return;}
        setDsdOptions(row,m_prefs);tracks.append(row);
    }
    const auto ref=tracks.takeFirst().toMap();
    if(!beginJob("benchmark"))return;
    m_task["total"]=tracks.size();
    const auto job=task;
    auto future=new QFutureWatcher<Map>(this);
    connect(future,&QFutureWatcher<Map>::finished,this,[this,future,job] {
        auto result=future->result();future->deleteLater();
        if(!job->stop() && !result.contains("error")) {
            result["ticket"]=m_task.value("ticket");
            m_benchmark=result;emit benchmarkChanged();
        }
        finishJob(str(result,"error"));
    });
    future->setFuture(QtConcurrent::run(&workers,[ref,tracks,options,job]{
        try{return benchmarkVersions(ref,tracks,options,job);}
        catch(const std::exception &e){return Map{{"error",QString::fromUtf8(e.what())}};}
    }));
}
}
