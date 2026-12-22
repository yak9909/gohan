#include "game/look_sync.hpp"
#include "game/look_packets.hpp"
#include "game/player_banks.hpp"

namespace gohan::game::look_sync {
namespace {
using namespace generated;
#define CALL(n) reinterpret_cast<n##_t>(n##_addr)
constexpr unsigned ActorPacket = 2236;                               // プレイヤーの実体の中: 今の状態の知らせ
constexpr unsigned NetOwnIndex = 78440, NetPeers = 78444;            // 通信の管理役の中: 自分の番号と、いる人の印
constexpr unsigned NetOwnBlock = 78388, NetOwnBlockBytes = 50;       // セーブと一緒に送る、自分の情報
constexpr unsigned ProfileTransfer = 11;                             // セーブ丸ごとの転送。参加した時にゲームが送る物と同じ
constexpr unsigned TimeLimit = 300;                                  // 10 秒で受け付けられなければ諦める
constexpr std::uint8_t MiiPlain = 1;                                 // Mii の欄の直後の印: 手元の形（送る形は 2）

static_assert(sizeof(AcnlPlayerSave) == 42112 && offsetof(AcnlPlayerSave, unk_5540) == 21824);
bool wanted = false;
unsigned waiting = 0; // セーブをまだ送っていない相手の印
unsigned missed = 0;  // 時間切れで送れなかった相手の印。次に決めた時に送り直す
unsigned frames = 0;

std::uint8_t *Net() {
    auto *net = static_cast<std::uint8_t *>(*reinterpret_cast<g_NetGameMgrPtr_t *>(g_NetGameMgrPtr_addr));
    return memory::IsHeapPointer(reinterpret_cast<std::uintptr_t>(net)) ? net : nullptr;
}
unsigned Others() { // 自分のほかにいる人の印
    const auto *net = Net();
    if (!net || !reinterpret_cast<int (*)()>(Net_IsMultiplayer_addr)()) return 0;
    const unsigned own = net[NetOwnIndex];
    return net[NetPeers] & 0xFu & ~(own < 4 ? 1u << own : 0u);
}
// セーブを送ってよい相手。受け手は、送り手の番号に 3 を足したセーブ番号へ書く。ゲスト（1〜3）は訪問者用の 4〜6 に入るが、
// ホスト（0）は 3、つまり相手が持つ町のデータの 4 人目の住人を上書きしてしまう。ホストからは絶対に送らない。
unsigned SaveReceivers() {
    const unsigned others = Others();
    if (!others) return 0;
    const unsigned own = Net()[NetOwnIndex];
    return own >= 1 && own <= 3 ? others : 0;
}
// 髪型・髪の色・目の色。相手の画面ですぐ変わる。
void SendLook(std::uint8_t *actor, const PlayerLookRecord &look) {
    auto &current = *reinterpret_cast<StatePacket *>(actor + ActorPacket);
    StatePacket packets[LookPackets];
    LookSequence(current, look, packets);
    current.serial = packets[LookPackets - 1].serial;
    for (const auto &packet : packets) CALL(vc_SENDPACKETFUNC)(char(player::LocalIndex()), &packet);
}
// 目の形は、セーブを丸ごと送る時にしか伝わらない。相手の画面では、相手が建物を出入りした時に変わる。
void SendSave(AcnlPlayerSave &save) {
    const int net = int(reinterpret_cast<std::uintptr_t>(Net()));
    const auto ready = [&](unsigned peer) { return (waiting >> peer & 1u) && reinterpret_cast<int (*)(int, unsigned, int, int)>(NetTransfer_CanQueueForPeer_addr)(net, peer, 1, 1); };
    bool any = false;
    for (unsigned peer = 0; peer < 4; ++peer) any = ready(peer) || any;
    if (!any) return;
    // Mii は送る形に変えてから渡し、このフレームの中で必ず戻す。渡した中身は、受け付けられた時に写される。
    const bool plain = save.unk_5540[0] == MiiPlain;
    const bool packed = CALL(Save_PackPlayerMii)(&save) != 0;
    if (packed) {
        const void *parts[] = {&save, Net() + NetOwnBlock};
        const unsigned sizes[] = {sizeof(save), NetOwnBlockBytes};
        for (unsigned peer = 0; peer < 4; ++peer)
            if (ready(peer) && CALL(NetTransfer_SendSegments)(net, peer, parts, sizes, 2, ACNL_TransferType(ProfileTransfer), 0, 1, 0))
                waiting &= ~(1u << peer);
    }
    if (plain) CALL(Save_UnpackPlayerMii)(&save);
}
#undef CALL
} // namespace

void Request(bool eye_shape) {
    wanted = true;
    if (!eye_shape && !missed) return;
    waiting = SaveReceivers() & (eye_shape ? 0xFu : waiting | missed);
    missed = 0;
    frames = 0;
}
void Step() {
    if (!wanted && !waiting) return;
    waiting &= SaveReceivers(); // 抜けた人は待たない
    auto *actor = static_cast<std::uint8_t *>(player::LocalActor());
    auto *save = player_banks::OwnSave();
    if (wanted && actor && save && Others()) SendLook(actor, save->look);
    wanted = false;
    if (!waiting) return;
    if (save) SendSave(*save);
    if (++frames > TimeLimit) {
        missed = waiting;
        waiting = 0;
    }
}
} // namespace gohan::game::look_sync
