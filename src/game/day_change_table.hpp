// 日替わりの本体が、処理を 1 つずつ呼ぶ所の表。並びは spec/menu.toml の選択肢と同じ。
#pragma once
#include <cstdint>

namespace gohan::game::day_change {
// Skip: 呼び出しを飛ばす。Zero: 呼ばずに 0 を返した事にする。SkipRegister: 番地をレジスタに入れた呼び出しを飛ばす。
// KeepItems: 足元の属性を作る呼び出しは残し、削除フラグだけを0にする。
// SkipArm・ZeroArm・ReturnArm: ARM の呼び出し（後の 1 つは、最後の飛び移り）。
enum class How : std::uint8_t { Skip, Zero, SkipRegister, SkipArm, ZeroArm, ReturnArm, KeepItems };
struct Site { std::uint32_t address; How how; std::uint32_t crc; }; // crc: 元の 4 バイト（SkipRegister と KeepItems は 2 バイト＋ 0）
struct Option { std::uint8_t first, count; };
struct Group { std::uint8_t first, count; };
inline constexpr Site Sites[] = {
    {0x00104D64, How::Skip, 0xDD45FC1A}, {0x001067F4, How::Skip, 0xD0B7B743}, // 苗と木の成長
    {0x002FDB12, How::Skip, 0x10B6DA3E}, // 竹が広がる
    {0x00104EB0, How::Skip, 0xBD33E095}, {0x00104F34, How::Skip, 0x2093905D}, {0x0010503A, How::Skip, 0xD9B946CD}, // 花が枯れる
    {0x00104EC8, How::Skip, 0x56B6F691}, {0x00106878, How::Skip, 0xA2DA79FD}, {0x00115AD6, How::Skip, 0xB2C62EC4}, // 花の交配
    {0x00105012, How::Skip, 0x6C42A325}, // 花が自然に咲く
    {0x0010514A, How::Skip, 0x565095CD}, {0x00105168, How::Skip, 0x0E8EBFF1}, // 雑草が生える
    {0x001051B2, How::Skip, 0x2A0DC46C}, // クローバー
    {0x0010576A, How::Skip, 0xCF0D84A3}, {0x0010577A, How::Skip, 0x07D40EAB}, {0x0010578C, How::Skip, 0xAAA574A1}, {0x00105846, How::Skip, 0xF43DE411}, // タンポポ
    {0x0010566C, How::Skip, 0xDBE4FEBB}, {0x001056E6, How::Skip, 0x9786353A}, {0x001056FC, How::Skip, 0x9205B1AC}, // キノコ
    {0x00105606, How::Skip, 0x9C6FACF4}, // ラフレシア
    {0x00104DFC, How::Skip, 0xAEEBEDFE}, // ジェイコブズラダー
    {0x001184A0, How::Skip, 0x1DF53CAC}, {0x001184D6, How::Skip, 0x292ED3E8}, // しばふの濃さ
    {0x001051DC, How::Skip, 0x0A279E83}, // 化石
    {0x00105204, How::Skip, 0x248949D6}, // 落とし穴のタネ
    {0x00105222, How::Skip, 0x12AD0161}, // ハニワ
    {0x00105920, How::Skip, 0x09508311}, // 新しい岩
    {0x00105238, How::Skip, 0xC045CFA1}, {0x00105248, How::Skip, 0x734240F3}, // 岩の中身
    {0x001064A4, How::Skip, 0x533BB094}, {0x001064C8, How::Skip, 0x2BCFC047}, // 貝がら
    {0x00105484, How::Skip, 0x6B83F73F}, // ハチの巣
    {0x001054A4, How::Skip, 0xB74BD7F8}, // 木の中の家具
    {0x00105566, How::SkipRegister, 0x2C658D12}, // お金のなる木
    {0x0010539A, How::SkipRegister, 0x2C658D12}, // 光る木
    {0x0010661A, How::Skip, 0xC7C17106}, {0x0010662E, How::Skip, 0x3D2E998C}, {0x00106658, How::Skip, 0x0A9B7F98}, // イースターのタマゴ
    {0x00118624, How::KeepItems, 0xA1B5FE99}, // 建物の下の物を消す
    {0x00103E56, How::Skip, 0x85BBEFF9}, // 天気
    {0x001043BC, How::Skip, 0x0C0F327E}, {0x001043D0, How::Skip, 0xC4D6B876}, {0x001043D8, How::Skip, 0x84820DA8}, // 行事
    {0x0010441C, How::Skip, 0xFF93D528}, // 公共事業の完成
    {0x00103EA4, How::Skip, 0x61CC651E}, {0x00104432, How::Skip, 0x703E9872}, // 掲示板の公共事業
    {0x00103B70, How::Skip, 0x8455FD42}, // 掲示板の行事
    {0x00103B0E, How::Skip, 0xAB1EEC66}, // 草むしりの日
    {0x00104438, How::Skip, 0x85932598}, {0x00103ACA, How::Skip, 0x9E6896C5}, {0x00103AEE, How::Skip, 0x7318C2B4}, // 村の環境の評価
    {0x00103D4E, How::Skip, 0x9D2E6724}, // 交番の落とし物
    {0x00103B5A, How::Skip, 0x24B52E5E}, {0x00103B7A, How::Skip, 0xC5859770}, // 釣り大会の結果
    {0x00103B68, How::Skip, 0x61EDCAA5}, {0x00103B84, How::Skip, 0x501F4D4C}, // 虫とり大会の結果
    {0x00103C04, How::Skip, 0x32DC02B8}, {0x00103D40, How::Skip, 0x025893DF}, // カブがくさる
    {0x00103B40, How::Skip, 0x873C1E4E}, // カブの値段
    {0x00118568, How::Skip, 0xBB4CB159}, // 家の増築
    {0x00103AFE, How::Skip, 0x3C23EFEB}, // 家の採点
    {0x00103D60, How::Skip, 0xA6EBA837}, // かんばんの整理
    {0x001144E4, How::Skip, 0xB016E3C8}, // 商店の品
    {0x001144EA, How::Skip, 0xCD336674}, // 服屋の品
    {0x001144F0, How::Skip, 0x07F914CE}, // ぼうし屋の品
    {0x001144F8, How::Skip, 0x9B9D3E6A}, // ガーデンセンターの品
    {0x00114500, How::Skip, 0x4494FC46}, // つねきちの品
    {0x00114506, How::Skip, 0x4A1F681E}, // くつ屋の品
    {0x0011450E, How::Skip, 0xCAFFD6FF}, // リサイクルの品
    {0x00114516, How::Skip, 0x66F971A5}, // 博物館の売店の品
    {0x0011451E, How::Skip, 0xBE80F2B6}, // 家の外側の品
    {0x00114528, How::Skip, 0x6B690415}, // グレースの品
    {0x00114532, How::Skip, 0xECE06441}, // ほかの店の品1
    {0x0011453A, How::Skip, 0xEE9AB1FB}, // ほかの店の品2
    {0x00114542, How::Skip, 0x3A0DCD02}, // ほかの店の品3
    {0x0011471A, How::Skip, 0x6894DB1B}, // 商店の改築
    {0x00114724, How::Skip, 0xAA8801AE}, // ガーデンセンターの改築
    {0x00114738, How::Skip, 0x344BC11D}, // くつ屋の開店
    {0x00114742, How::Skip, 0xA8679A50}, // 博物館の売店の開店
    {0x0011478E, How::Skip, 0x03BECA34}, // 美容室の開店
    {0x00114770, How::Skip, 0xE56000EA}, // ほかの店の開店
    {0x0011475C, How::Skip, 0x82DABC41}, // リサイクルの売り上げ
    {0x00114766, How::Skip, 0xB44424C0}, // 家の外側の注文
    {0x00114752, How::Skip, 0xB9CBEF78}, // あずけた品の期限
    {0x00103E98, How::Skip, 0x2B3E0D58}, // 郵便局からの配達
    {0x00118964, How::Skip, 0x1AA6E41B}, // 出した手紙を送る
    {0x00103E86, How::Skip, 0x1AA96CD4}, // オートキャンプ場
    {0x00104442, How::Skip, 0x6128FD90}, // 博物館
    {0x0011472E, How::Skip, 0xC750E512}, // つねきち
    {0x00118980, How::Skip, 0x5289B904}, // 季節のお客さん
    {0x00103BA4, How::Skip, 0x0CFA1697}, // おかあさん
    {0x00118856, How::Zero, 0x24C45702}, {0x006BD2A8, How::ZeroArm, 0x99DD3DB2}, // 流れ星のお礼
    {0x006BD2E8, How::ZeroArm, 0x55AF44D6}, // しずえ
    {0x001188BE, How::Skip, 0x97CAF09F}, // ナゾのネコ
    {0x00118994, How::Skip, 0x421A61E3}, // 貯金の利息とお礼
    {0x001189A2, How::Skip, 0x1862E028}, {0x00103DA4, How::Zero, 0x313F3450}, // 任天堂
    {0x00103B1C, How::Skip, 0xB76FC65B}, // たぬきハウジング
    {0x005CC984, How::SkipArm, 0xAAF3A1EE}, // はじめての手紙
    {0x005CC990, How::SkipArm, 0x96B3C69A}, // 家のお知らせ
    {0x005CC99C, How::ReturnArm, 0xB9B07C9E}, // 花のお知らせ
    {0x0010F0C6, How::Zero, 0x77556A91}, // 引っ越し
    {0x0010F0E2, How::Skip, 0xDBE0259D}, // キャンプ場のお客さん
    {0x0010F0FC, How::Skip, 0x45630813}, // タイムカプセルなど
    {0x00118822, How::Skip, 0xDD96BE1D}, // 寝ぐせと連続の日数
    {0x0011882C, How::Skip, 0xF08568DD}, // 1週間の行動の評価
    {0x0011898C, How::Skip, 0x3582B8CB}, // 頼まれごとの期限
    {0x00103D6C, How::Skip, 0x64F9EDAB}, // チケットの課題
    {0x001188C6, How::Skip, 0x97C80C9A}, // 1日1回の記録を消す
    {0x001043EC, How::Skip, 0xBF100D5A}, // 季節の持ち物
    {0x005254C8, How::SkipArm, 0x84ECDA1D}, {0x00525458, How::SkipArm, 0x57D42FCF}, // すれちがいの受け取り
};
inline constexpr Option Options[] = {{0, 2}, {2, 1}, {3, 3}, {6, 3}, {9, 1}, {10, 2}, {12, 1}, {13, 4}, {17, 3}, {20, 1}, {21, 1}, {22, 2}, {24, 1}, {25, 1}, {26, 1}, {27, 1}, {28, 2}, {30, 2}, {32, 1}, {33, 1}, {34, 1}, {35, 1}, {36, 3}, {39, 1}, {40, 1}, {41, 3}, {44, 1}, {45, 2}, {47, 1}, {48, 1}, {49, 3}, {52, 1}, {53, 2}, {55, 2}, {57, 2}, {59, 1}, {60, 1}, {61, 1}, {62, 1}, {63, 1}, {64, 1}, {65, 1}, {66, 1}, {67, 1}, {68, 1}, {69, 1}, {70, 1}, {71, 1}, {72, 1}, {73, 1}, {74, 1}, {75, 1}, {76, 1}, {77, 1}, {78, 1}, {79, 1}, {80, 1}, {81, 1}, {82, 1}, {83, 1}, {84, 1}, {85, 1}, {86, 1}, {87, 1}, {88, 1}, {89, 1}, {90, 1}, {91, 1}, {92, 2}, {94, 1}, {95, 1}, {96, 1}, {97, 2}, {99, 1}, {100, 1}, {101, 1}, {102, 1}, {103, 1}, {104, 1}, {105, 1}, {106, 1}, {107, 1}, {108, 1}, {109, 1}, {110, 1}, {111, 1}, {112, 2}};
enum GroupId : unsigned { Plants, Ground, Town, Shops, Mail, People, GroupCount };
inline constexpr Group Groups[GroupCount] = {{0, 12}, {12, 12}, {24, 15}, {39, 22}, {61, 16}, {77, 10}};
} // namespace gohan::game::day_change
