#pragma once
#include <string>
#include <cstdint>
#include <vector>

// 純正の一覧の退場・資源返却を手動で進める代役。機能側の実フレーム処理を検証する。
namespace gohan::ui::native_panels {
struct CatalogFake {bool used=false;bool InUse()const{return used;}};
struct ContentFake {
    int decision=-1;const char *failure="";
    int TakeDecision(){const int n=decision;decision=-1;return n;}
    const char *Failure()const{return failure;}
};
struct ChoiceFake {
    bool used=false,leaving=false,waiting=false;
    unsigned shows=0,closes=0;
    int cancel=-1;
    std::vector<std::u16string> lines;
    ContentFake content;
    bool InUse()const{return used;}
    bool Waiting()const{return waiting;}
    std::uint32_t Generation()const{return shows;}
    ContentFake &Content(){return content;}
    bool Show(std::vector<std::u16string> rows,int c){
        if(used)return false;
        used=true;leaving=false;waiting=false;content={};lines=std::move(rows);cancel=c;++shows;return true;
    }
    void Close(){leaving=true;++closes;}
    void Drain(){used=leaving=waiting=false;}
};
inline CatalogFake &Catalog(){static CatalogFake p;return p;}
inline ChoiceFake &Choices(){static ChoiceFake p;return p;}
}
