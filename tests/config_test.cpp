#include "config.h"
#include <QCoreApplication>
#include <QJsonDocument>
#include <iostream>
#include <stdexcept>
static void check(bool b){if(!b)throw std::runtime_error("test assertion failed");}
static void checkSplitRouting(const QString &link)
{
    Options options;
    options.manual = 0;
    options.blockQuic = true;
    options.splitMode = SplitMode::Exclude;
    options.splitApps = {"chrome.exe", "C:\\Program Files\\Test\\Test.exe", "chrome.exe"};

    auto config = makeConfig({link}, options);
    auto rules = config["routing"].toObject()["rules"].toArray();
    const auto exclusion = rules.at(2).toObject();
    check(exclusion["inboundTag"].toArray() == QJsonArray{"mcat-tun"});
    check(exclusion["process"].toArray() == QJsonArray({"chrome", "C:/Program Files/Test/Test.exe"}));
    check(exclusion["outboundTag"].toString() == "mcat-direct");
    check(rules.at(3).toObject()["outboundTag"].toString() == "mcat-block");

    options.splitMode = SplitMode::Include;
    options.manual = -1;
    config = makeConfig({link}, options);
    rules = config["routing"].toObject()["rules"].toArray();
    check(rules.at(2).toObject()["process"] == exclusion["process"]);
    check(rules.at(2).toObject()["outboundTag"].toString() == "mcat-block");
    check(rules.at(3).toObject()["balancerTag"].toString() == "mcat-auto");
    check(rules.at(4).toObject()["outboundTag"].toString() == "mcat-direct");
    check(rules.at(5).toObject()["balancerTag"].toString() == "mcat-auto");
    check(rules.at(2).toObject()["inboundTag"].toArray() == QJsonArray{"mcat-tun"});

    options.android = true;
    options.splitApps = {"com.android.chrome"};
    config = makeConfig({link}, options);
    check(!QJsonDocument(config).toJson().contains("mcat-direct"));
    check(splitApplications(options) == QStringList{"com.android.chrome"});
    options.splitApps.clear();
    bool rejected = false;
    try {
        makeConfig({link}, options);
    } catch (const std::runtime_error &) {
        rejected = true;
    }
    check(rejected);
    options.android = false;
    options.mode = "system";
    check(!QJsonDocument(makeConfig({link}, options)).toJson().contains("mcat-direct"));
}
int main(int argc,char **argv){QCoreApplication a(argc,argv);try{QString s="vless://12345678-1234-4234-8234-1234567890ab@cdn.example.com:443?type=ws&security=tls&path=%2Fmcat&encryption=mlkem768x25519plus.native.0rtt.TEST%2Babc%3D#Bunny";checkSplitRouting(s);auto p=parseProfile(s);check(p.path=="/mcat"&&p.name=="Bunny"&&p.encryption.endsWith("TEST+abc="));Options o;auto c=makeConfig({s},o);auto in=c["inbounds"].toArray();check(in.size()==3);auto t=in.at(2).toObject()["settings"].toObject();check(t["mtu"].toInt()==1400);check(t["autoOutboundsInterface"].toString()=="auto");auto r=c["routing"].toObject()["rules"].toArray();check(r.at(0).toObject()["outboundTag"].toString()=="mcat-dns");check(c["dns"].toObject()["tag"].toString()=="mcat-dns-upstream");check(!QJsonDocument(c).toJson().contains("freedom"));o.manual=0;o.blockQuic=true;o.mtu=1280;o.ipv4Dns=true;auto m=makeConfig({s},o);auto rules=m["routing"].toObject()["rules"].toArray();check(rules.at(1).toObject()["outboundTag"].toString()=="mcat-route-0");check(rules.at(2).toObject()["outboundTag"].toString()=="mcat-block");check(m["dns"].toObject()["queryStrategy"].toString()=="UseIPv4");o.android=true;auto ac=makeConfig({s},o);auto at=ac["inbounds"].toArray().at(2).toObject()["settings"].toObject();check(!at.contains("autoOutboundsInterface")&&!at.contains("autoSystemRoutingTable")&&!at.contains("autoSystemWfpBlockLeak"));check(at["mtu"].toInt()==1280);check(ac["dns"].toObject()["tag"].toString()=="mcat-dns-upstream");o.android=false;o.mode="local";check(makeConfig({s},o)["inbounds"].toArray().size()==2);bool rejected=false;try{parseProfile(s.section("&encryption=",0,0)+"&encryption=none");}catch(...){rejected=true;}check(rejected);std::cout<<"Config assertions OK\n";return 0;}catch(const std::exception&e){std::cerr<<e.what()<<'\n';return 1;}}
