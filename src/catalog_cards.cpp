// Read-only catalogue view. Keys identify original text, never a menu translation or a web description.
#include "kerosene.h"
#include "catalog_cards.h"
#include <algorithm>
#include <map>
#include <cstring>

namespace cards {
namespace {
struct Fauna { uint64_t id; uint32_t name,description; const char *model,*category; };
struct Entry { uint32_t id,name,description; };
#include "catalog_extra.inc"
template<class T, size_t N, class K>
const T* record(const T (&table)[N],K id) {
    auto it=std::lower_bound(table,table+N,id,[](const T& row,K k){return row.id<k;});
    return it!=table+N && it->id==id ? it : nullptr;
}
using Labels = std::map<uint32_t, std::string>;
Labels english, selected;
std::string language;
using LabelGet = int (*)(uint32_t, char*, int);
LabelGet getLabel = nullptr;
std::map<uint32_t, std::string> checked;

// The local index is built from the player's text resources. No changes to game settings on a menu language switch.
Labels readLabels(const std::string& code) {
    Labels out;
    const auto path = util::dataDir() + L"cache\\catalog\\" + util::toWide(code) + L".bin";
    FILE* file = _wfopen(path.c_str(), L"rb");
    if (!file) return {};
    uint32_t header[2];
    bool ok = fread(header, 4, 2, file) == 2 && header[0] == 0x314C434B && header[1] <= 8000;
    for (unsigned i = 0; ok && i < header[1]; ++i) {
        uint32_t id; uint16_t n;
        if (fread(&id,4,1,file)!=1 || fread(&n,2,1,file)!=1 || !id || !n || n>4096) { ok=false; break; }
        std::string value(n, '\0');
        ok = fread(value.data(),1,n,file)==n && value.find('\0')==std::string::npos && out.emplace(id,std::move(value)).second;
    }
    if (ok) ok = fgetc(file)==EOF && !ferror(file);
    fclose(file);
    if (!ok) out.clear();
    return out;
}
// Base ratings only. Do not represent them as measurements of a specific setup.
void basePerformance(Data& out,const std::string& model,bool modified) {
    using Scores=std::array<uint16_t,7>;
    static const auto ratings=[](){
        std::map<std::string,Scores> rows;
        FILE* f=_wfopen((util::dataDir()+L"cache\\catalog\\base.bin").c_str(),L"rb");
        if (!f) return rows;
        uint32_t header[2];
        bool ok=fread(header,4,2,f)==2 && header[0]==0x3152564B && header[1]<=4096;
        for (unsigned i=0;ok && i<header[1];++i) {
            char name[32]; Scores score;
            ok=fread(name,1,sizeof name,f)==sizeof name && name[0] && !name[31] &&
               fread(score.data(),2,7,f)==7 && score[0]<=9999 && score[1]<=9999 &&
               rows.emplace(name,score).second;
        }
        if (!ok || fgetc(f)!=EOF || ferror(f)) rows.clear();
        fclose(f);
        return rows;
    }();
    auto it=ratings.find(model);
    if (it==ratings.end()) return;
    if (modified) {
        // Shared model data is not a measurement of the selected build.
        out.ratingScope=language=="zh-CN" ? "基础款" : text(0x00C8182E);
        if (language=="tr-TR") out.ratingScope=i18n::tr("Base model");
        if (out.ratingScope.empty()) return;
    }
    const auto& score=it->second;
    out.road=score[0]; out.offroad=score[1];
    const uint32_t keys[]={0x0968799F,0x87FA1F00,0x2094CFEC,0x9701E5DC,0x10D2C716};
    for (int i=0;i<5;++i) {
        auto label=text(keys[i]);
        if (language=="tr-TR" && !selected.count(keys[i])) label=i18n::tr(label);
        int value=score[i+2];
        if (!label.empty() && value>0)
            out.metrics.emplace_back(label,util::fmt("%d.%d",value/10,value%10));
    }
}
const Details* lookup(uint32_t id) {
    auto it = std::lower_bound(std::begin(details),std::end(details),id,[](const Details& a,uint32_t b){return a.id<b;});
    return it!=std::end(details) && it->id==id ? it : nullptr;
}
const BaseVehicle* baseRow(const std::string& model) {
    for (auto& b : models) if (model == b.model) return &b;
    return nullptr;
}
std::string raw(uint32_t k) {
    if (!k) return {};
    auto known = checked.find(k);
    if (known != checked.end()) return known->second;
    auto local = selected.find(k), fallback = english.find(k);
    auto ref = local!=selected.end() ? &local->second : fallback!=english.end() ? &fallback->second : nullptr;
    if (!ref) return {};
    // ViceHook exposes only the game's active language and may see label overrides.
    // Accept a live value only if the original in the requested language agrees.
    if (getLabel) {
        char buf[4097] = {};
        int n = getLabel(k,buf,int(sizeof buf));
        if (n>0 && size_t(n)==ref->size() && !memcmp(buf,ref->data(),n))
            return checked.emplace(k,std::string(buf,size_t(n))).first->second;
    }
    return checked.emplace(k,*ref).first->second;
}
std::string clean(const std::string& v) {
    std::string r;
    for (size_t i=0;i<v.size();) {
        if (v[i]=='~') {
            auto end=v.find('~',i+1);
            if (end!=std::string::npos && end-i<60) {
                if (v.substr(i,end-i+1)=="~n~") r+=' ';
                i=end+1; continue;
            }
        }
        r+=v[i++];
    }
    return util::trim(r);
}
void add(std::vector<std::string>& v, const std::string& s) { if (!s.empty()) v.push_back(s); }
std::string join(const std::string& a,const std::string& b) {
    return a.empty()?b:b.empty()||a==b?a:a+" · "+b;
}
void cardBack(Data& out,const std::string& value,int deck) {
    if ((deck>11 && deck!=16) || value.empty()) return;
    std::vector<std::string> lines;
    for (size_t i=0;i<value.size();) {
        auto end=value.find("~n~",i);
        add(lines,clean(value.substr(i,end-i)));
        if (end==std::string::npos) break;
        i=end+3;
    }
    for (size_t i=0; i<lines.size(); ++i) {
        const auto& line=lines[i];
        size_t p=line.find('|'), n=1;
        if (p==std::string::npos) p=line.find(':');
        if (p==std::string::npos) p=line.find("："),n=3;
        if (!p || p==std::string::npos) continue;
        auto label=util::trim(line.substr(0,p)), v=util::trim(line.substr(p+n));
        // Some labels put the separator inside the last word ("Combate:s 1832").
        // Keep the native letters and accept only a separate numeric suffix.
        if (!v.empty() && v.front()>='a' && v.front()<='z' && v.size()>2 && v[1]==' ' &&
            v[2]>='0' && v[2]<='9' && p+n<line.size() && line[p+n]==v.front()) {
            label+=v.front();
            v=util::trim(v.substr(2));
        }
        if (label.empty() || v.find_first_of("0123456789")==std::string::npos ||
            v.find_first_not_of("0123456789.,% -+  ")!=std::string::npos) continue;
        out.metrics.emplace_back(label,v);
        if (out.metrics.size()==4) {
            if (deck<10 && i+1<lines.size() && lines[i+1].find('|')==std::string::npos) {
                out.role=lines[i+1];
                if (i+2<lines.size() && lines[i+2].find('|')==std::string::npos)
                    out.role=join(out.role,lines[i+2]);
            }
            return;
        }
    }
    out.metrics.clear();
}
} // namespace

void selectLanguage(const std::string& code) {
    language = code;
    checked.clear();
    if (english.empty()) english=readLabels("en-US");
    selected = language=="en-US" ? Labels{} : readLabels(language);
#ifdef _WIN32
    if (auto mod=GetModuleHandleW(L"ViceHook.dll"))
        getLabel=reinterpret_cast<LabelGet>(GetProcAddress(mod,"textLabelGet"));
#endif
    util::log("Catalog: %s, native text index %zu, English %zu",language.c_str(),selected.size(),english.size());
}
std::string text(uint32_t key) { return clean(raw(key)); }
std::string caption(Section id) {
    // Navigation only. These names describe the organization of the trainer.
    static const char* const en[]={"Standard Vehicles","Standout Vehicles","Special Variants","Standard Weapons","Unique Weapons","Unassigned","Preset not verified in game."};
    static const char* const zh[]={"普通载具","出众载具","特殊改款","普通武器","独特武器","未归包","这套改装预设尚未在游戏中核实。"};
    static constexpr uint32_t labels[]={0x00C8182E,0x7CB5BBB8,0x38BDC6BC,0x79D476DF,0x38BDC6BC,0x0D923CE8,0};
    if (language=="zh-CN") return zh[id];
    if (language=="tr-TR") {
        if (id==Special) return i18n::name("category","Special Versions",en[id]);
        if (id==UniqueGun) return i18n::tr("Unique Variants");
        if (id==Other) return i18n::tr("Other");
        return i18n::tr(en[id]);
    }
    auto s=language=="en-US"?std::string():text(labels[id]);
    return s.empty()?en[id]:s;
}
std::string field(uint32_t id, Field f) {
    auto row=lookup(id);
    if (!row) return {};
    auto value=text(row->labels[f]);
    // Turkish is a community locale in Kerosene. Resolve each existing domain
    // separately, without inventing translations for newly exposed game fields.
    if (language!="tr-TR" || selected.count(row->labels[f])) return value;
    if (f==Name) return i18n::nameHash(pack(id)?"item":"weapon",id,value);
    if (f==Description && !pack(id)) return i18n::nameHash("weapon_desc",id,value);
    if (f==Class || f==Caliber || f==Fire || f==Maker)
        return i18n::name("weapon_label",value,value);
    return value;
}
std::string itemName(uint32_t id,const std::string& original) {
    auto name=field(id,Name);
    return name.empty() ? original : name;
}
std::string description(uint32_t id) {return field(id,Description);}
std::string standoutName(const StandoutRow& v) {
    auto s=text(v.label);
    return s.empty()?util::fmt("%s [%08X]",v.model,v.preset):s;
}
std::string themeName(const Theme& v) {
    auto title=text(v.label);
    return title.empty()?util::fmt("%08X",v.label):title;
}
std::string vehicleName(const std::string& model,const std::string& setup,const std::string& original) {
    if (!setup.empty()) {
        for (auto& special : versions) {
            auto pos=setup.find("presets=");
            if (pos!=std::string::npos && model==special.model && setup.substr(pos)==special.setup) {
                auto name=text(special.label);
                if (name.empty()) {
                    // With no native preset label, preserve the spawner's own version name.
                    auto fallback=original;
                    if (setup.rfind("name=",0)==0 && pos>6 && setup[pos-1]==';')
                        fallback=setup.substr(5,pos-6);
                    return i18n::name("vehicle_variant",model+"|"+setup.substr(pos+8),fallback);
                }
                if (language=="tr-TR" && !selected.count(special.label))
                    return i18n::name("vehicle_variant",model+"|"+setup.substr(pos+8),name);
                return name;
            }
        }
        return original;
    }
    auto b=baseRow(model);
    auto s=b?text(b->label):std::string();
    if (b && language=="tr-TR" && !selected.count(b->label))
        s=i18n::name("vehicle",model,s);
    return s.empty()?original:s;
}
const StandoutRow* standout(uint64_t model,const std::string& setup) {
    if (!setup.empty()) for (auto& v:standouts) if (v.baseKey==model && v.setup==setup) return &v;
    return nullptr;
}
std::string packName(int index) {
    auto s=index>=0 && size_t(index)<std::size(decks)?text(decks[index]):std::string();
    return !s.empty()?s: index==int(std::size(decks))-1?caption(Other):std::to_string(index+1);
}
const PackEntry* pack(uint32_t id) {
    for (auto& p:packs) if (p.id==id) return &p;
    return nullptr;
}
namespace {
struct CardCaption { std::string title,edition; };
CardCaption parseCaption(uint32_t id) {
    auto name=field(id,Subject);
    auto full=field(id,Name);
    if (name.empty()) return {full,{}};
    // The short in-game label is unqualified on all single editions. The long
    // label adds "Standard" even there, so only read its suffix on variants.
    size_t left=name.rfind("（"), end=name.rfind("）");
    size_t step=3;
    if (left==std::string::npos) {
        left=name.rfind('('); end=name.rfind(')'); step=1;
    }
    bool multi=left!=std::string::npos && end!=std::string::npos && end>left && end+step==name.size();
    auto trim=[](std::string value){
        value=util::trim(value);
        while (value.size()>=2 && value.compare(value.size()-2,2,"\xC2\xA0")==0) value.resize(value.size()-2);
        return util::trim(value);
    };
    std::string title=multi?trim(name.substr(0,left)):name;
    std::string edition=multi?trim(name.substr(left+step,end-left-step)):"";
    if (multi || language=="tr-TR") {
        for (const std::string sep:{"：",": "," - "," – ","\xC2\xA0– "," — "}) {
            auto p=full.rfind(sep);
            if (p==std::string::npos || p==0) continue;
            if (language=="tr-TR") title=trim(full.substr(0,p));
            if (multi) edition=trim(full.substr(p+sep.size()));
            break;
        }
    }
    return {title,edition};
}
CardCaption cardCaption(uint32_t id) {
    // A few translations spell the same subject differently on one foil.
    // Keep its grade, and use the in-game spelling shared by the other editions.
    auto c=parseCaption(id);
    const auto* row=pack(id);
    if (c.edition.empty() || !row) return c;
    std::map<std::string,int> names;
    for (const auto& other:packs) {
        if (other.deck!=row->deck || other.subject!=row->subject) continue;
        auto name=parseCaption(other.id).title;
        if (!name.empty()) ++names[name];
    }
    int highest=names[c.title];
    for (auto& pair:names) if (pair.second>highest) { highest=pair.second; c.title=pair.first; }
    return c;
}
}
std::string subject(uint32_t id) {return cardCaption(id).title;}
std::string cardLabel(uint32_t id) {
    auto c=cardCaption(id);
    if (c.edition.empty()) return c.title;
    if (language=="zh-CN" || language=="zh-TW" || language=="ja-JP") return c.title+"（"+c.edition+"）";
    return c.title+" ("+c.edition+")";
}
std::string goodName(uint32_t id,const std::string& fallback) {
    auto row=record(goods,id);
    auto v=row?text(row->name):std::string();
    return v.empty() || (language=="tr-TR" && !fallback.empty()) ? fallback : v;
}
std::string goodInfo(uint32_t id,const std::string& fallback) {
    auto row=record(goods,id);
    auto v=row?text(row->description):std::string();
    return v.empty() || (language=="tr-TR" && !fallback.empty()) ? fallback : v;
}
Data animal(uint64_t id) {
    Data out;
    auto a=record(fauna,id);
    if (!a) return out;
    out.kind=Data::Animal;
    out.title=text(a->name);
    if (language=="tr-TR" || out.title.empty()) out.title=i18n::name("ped",a->model,out.title);
    out.description=text(a->description);
    add(out.tags,i18n::name("category","Animals","Animals"));
    add(out.tags,i18n::name("category",a->category,a->category));
    return out;
}
uint64_t kitPicture(const std::string& model,const std::string& setup) {
    // Each photo represents a verified kit. Never match on the base model alone.
    auto pos=setup.find("presets=");
    if (pos==std::string::npos) return 0;
    const auto list=setup.substr(pos);
    if (model=="lowline" && list=="presets=0x25A217E7,0xFEB8CA15,0xF8C7DE61,0xA8CE1EF9,0x8FAD92A8,0xAA183385")
        return 0x78C31B5EE1F4DBC4ull; // GRID_SML_L_VEH_LOWLINE_POLICE
    if (model=="stanierg2" && list=="presets=0x56C55834,0x9B0D3072,0x6A501E37")
        return 0xD8C0E56EC5D2FD4Cull; // GRID_SML_L_VEH_STANIERG2_TAXI
    return 0;
}
Data vehicle(const std::string& model,const std::string& category,const std::string& setup,const StandoutRow* v) {
    Data out;
    const auto* b=baseRow(model);
    if (!b) return out;
    out.kind=Data::Vehicle;
    add(out.tags,caption(v?Standout:setup.empty()?StandardVehicle:Special));
    if (v) add(out.tags,themeName(themes[v->theme]));
    auto cls=text(b->category);
    add(out.tags,cls.empty() || language=="tr-TR"?category:cls);
    basePerformance(out,model,v || !setup.empty());
    auto baseName=vehicleName(model,{},text(b->label));
    if (!v && !setup.empty()) {
        if (!kitPicture(model,setup)) add(out.tags,text(0x00C8182E));
        out.title=vehicleName(model,setup,baseName);
        return out;
    }
    out.title=v?text(v->label):baseName;
    out.line=join(text(b->make),baseName);
    out.maker=text(b->era);
    out.description=text(v?v->description:b->description);
    if (out.title==out.line) out.line.clear();
    return out;
}
Data weapon(uint32_t id,uint32_t base,const std::string& category) {
    Data out;
    auto r=lookup(id);
    if (!r) return out;
    out.kind=Data::Weapon;
    add(out.tags,caption(base?Special:StandardGun));
    add(out.tags,category);
    out.title=field(id,Name);
    out.line=field(id,Class);
    if (base) out.line=join(out.line,field(base,Name));
    out.maker=field(id,Maker);
    out.description=description(id);
    if (out.line==out.title) out.line.clear();
    out.fittings=r->fittings;
    add(out.specs,field(id,Caliber));
    add(out.specs,field(id,Fire));
    if (r->stats[4] && !base) {
        auto label=text(0xD69B1071);
        if (language=="tr-TR" && !selected.count(0xD69B1071)) label=i18n::tr(label);
        if (!label.empty()) add(out.specs,label+" "+std::to_string(r->stats[4]));
    }
    if (!base && r->stats[0]) {
        constexpr uint32_t keys[]={0xE6802F30,0x11C4AAB3,0xF0F0D04D,0x13838836};
        for (int i=0;i<4;++i) {
            auto label=text(keys[i]);
            if (language=="tr-TR" && !selected.count(keys[i])) label=i18n::tr(label);
            if (!label.empty()) out.metrics.emplace_back(label,std::to_string(r->stats[i]));
        }
    }
    return out;
}
Data collectible(uint32_t id) {
    Data out;
    auto p=pack(id);
    if (!p) return out;
    out.kind=Data::Card;
    auto caption=cardCaption(id);
    out.title=caption.title;
    out.edition=caption.edition;
    if (decks[p->deck]) out.line=packName(p->deck);
    out.description=description(id);
    cardBack(out,raw(lookup(id)->labels[Back]),p->deck);
    return out;
}
} // namespace cards
