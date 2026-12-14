#pragma once

#include <cinttypes>
#include <cstdio>

#include <storage/storage.h>

#include "shared/pcap_format.h"
#include "shared/target.h"
#include "shared/uart_reply.h"

namespace airrounds {
namespace flipper {

// Adapts an open Storage file to the duck-typed File that pcap::validate reads: a read returns the
// byte count, advancing the file cursor, so validate walks the whole capture once.
class CaptureReadFile {
public:
    explicit CaptureReadFile(File* file)
        : file_(file) {
    }
    long read(uint8_t* data, size_t size) {
        return static_cast<long>(storage_file_read(file_, data, size));
    }

private:
    File* file_;
};

// Owns one open Storage file. A move hands the File* over and clears the source, so a class that
// holds one keeps a single owner under its defaulted moves. The destructor closes a file still open.
class OwnedFile {
public:
    OwnedFile() = default;
    OwnedFile(const OwnedFile&) = delete;
    OwnedFile& operator=(const OwnedFile&) = delete;
    OwnedFile(OwnedFile&& other) noexcept
        : file_(other.file_) {
        other.file_ = nullptr;
    }
    OwnedFile& operator=(OwnedFile&& other) noexcept {
        if(this != &other) {
            reset();
            file_ = other.file_;
            other.file_ = nullptr;
        }
        return *this;
    }
    ~OwnedFile() {
        reset();
    }

    File* get() const {
        return file_;
    }
    // Takes ownership of file, closing any file held before.
    void adopt(File* file) {
        reset();
        file_ = file;
    }
    // Gives up ownership without closing; the caller closes and frees the returned file.
    File* release() {
        File* file = file_;
        file_ = nullptr;
        return file;
    }
    void reset() {
        if(file_ != nullptr) {
            storage_file_close(file_);
            storage_file_free(file_);
            file_ = nullptr;
        }
    }

private:
    File* file_ = nullptr;
};

enum class Link {
    connecting,
    ready,
    lost,
    incompatible
};
enum class Request {
    none,
    hello,
    status,
    start,
    stop,
    scan,
    scan_read,
    scan_stop,
    firmware,
    modes,
    card,
    selftest,
    capture_read,
    capture_ack
};
// The board firmware version: not asked for, being read, not reported by an older board, or known.
enum class BoardFirmware {
    none,
    reading,
    unknown,
    known
};
// The board microSD state: not asked for, being read, confirmed absent, or confirmed present.
enum class BoardCard {
    none,
    reading,
    absent,
    present
};
// A board self-test run: not started, in flight, finished with a result, unsupported, or no answer.
enum class SelfTestRun {
    idle,
    running,
    done,
    unsupported,
    failed
};

class SessionClient {
public:
    using Send = void (*)(void*, const char*, size_t);

    SessionClient(Send send, void* context, uint64_t nonce, Storage* storage = nullptr)
        : send_(send)
        , context_(context)
        , nonce_(nonce & ~uart::readRequestBit)
        , storage_(storage) {
    }

    // The client owns the open staged-capture file through OwnedFile, so a copy is deleted and a
    // move hands the file to the new client; the moved-from client closes nothing.
    SessionClient(const SessionClient&) = delete;
    SessionClient& operator=(const SessionClient&) = delete;
    SessionClient(SessionClient&&) = default;
    SessionClient& operator=(SessionClient&&) = default;
    ~SessionClient() {
        dropPartialPull();
    }

    Link link() const {
        return link_;
    }
    Request pending() const {
        return pending_;
    }
    Request rejected() const {
        return rejected_;
    }
    uart::VisitId visitId() const {
        return {boot_, snapshot_.session};
    }
    uart::State state() const {
        return snapshot_.state;
    }
    uart::Outcome outcome() const {
        return snapshot_.outcome;
    }
    uart::JournalState journalState() const {
        // The board writes no journal for a Flipper-destination round, so it reports none; a
        // Flipper-side journal that failed to publish reports failed, as a board journal would.
        if(journalFailed_ && journalValid_ && journalBoot_ == boot_ &&
           journalSession_ == snapshot_.session) {
            return uart::JournalState::failed;
        }
        return snapshot_.journal;
    }

    const uart::RoundStatus& round() const {
        return snapshot_.round;
    }
    bool supportsRounds() const {
        return link_ == Link::ready && supportsRounds_;
    }

    bool supportsScan() const {
        return supportsScan_;
    }
    bool supportsRoundDetail() const {
        return supportsRoundDetail_;
    }
    uart::ScanState scanState() const {
        return scanState_;
    }

    BoardFirmware boardFirmware() const {
        return firmwareState_;
    }
    const char* firmware() const {
        return firmware_;
    }

    // Feature bit 6: the board runs a self-test and reports the microSD mount state.
    bool supportsSelfTest() const {
        return supportsSelfTest_;
    }
    // Feature bit 7: the board serves the Flipper-card capture pull.
    bool supportsFlipperCapture() const {
        return supportsFlipperCapture_;
    }
    // The destination a round_status_mode reply reported for the running round, 0 board or 1
    // Flipper. Valid only when hasRoundDestination() is true.
    uint8_t roundDestination() const {
        return snapshot_.dest;
    }
    bool hasRoundDestination() const {
        return snapshot_.hasDest;
    }
    BoardCard cardState() const {
        return cardState_;
    }
    // Block Scan and Capture only on a confirmed absent card; an unknown state does not block. The
    // board reports the card once after the hello, so the gate uses the connect-time state; the
    // firmware round preflight is the backstop for a card pulled after the connect.
    bool cardMissing() const {
        return cardState_ == BoardCard::absent;
    }

    SelfTestRun selfTestRun() const {
        return selfTestRun_;
    }
    const uart::SelfTest& selfTest() const {
        return selfTest_;
    }
    // Run the board self-test once; the result reaches selfTest() when selfTestRun() is done.
    void runSelfTest() {
        if(!supportsSelfTest_) {
            selfTestRun_ = SelfTestRun::unsupported;
        } else if(selfTestRun_ != SelfTestRun::running) {
            selfTestRun_ = SelfTestRun::running;
            selfTestPending_ = true;
        }
    }

    // Feature bit 5: the board lists capture modes and runs R5.
    bool supportsCaptureModes() const {
        return supportsCaptureModes_;
    }
    // True while a bit-5 board has not yet answered a modes read for this boot: the mode choice is
    // not confirmed, so the app shows "Mode pending" for a non-Beacon choice.
    bool modesPending() const {
        return supportsCaptureModes_ && modesPending_;
    }
    uint8_t boardModeCount() const {
        return boardModeCount_;
    }
    const uint8_t* boardModeIds() const {
        return boardModeIds_;
    }

    // The capture-mode wire ID a round_status_mode reply reported for the current round, when one
    // did. Until then reportedModeKnown() is false and the app uses the chosen mode's labels.
    bool reportedModeKnown() const {
        return snapshot_.hasMode;
    }
    uint8_t reportedMode() const {
        return snapshot_.mode;
    }

    // The app version string the Flipper-side session journal records. The app sets it once at
    // startup to FAP_VERSION; it must outlive the client, as the journal keeps the pointer.
    void setAppVersion(const char* version) {
        appVersion_ = version;
    }

    // Reads the board firmware version once, before the next status read.
    void requestFirmware() {
        if(firmwareState_ != BoardFirmware::known) {
            firmwareState_ = BoardFirmware::reading;
            firmware_[0] = '\0';
        }
    }
    const uart::ScanList& scanResults() const {
        return scanResults_;
    }

    bool canStart(size_t count = 1) const {
        const size_t limit = supportsScan_    ? session::Profile::capacity :
                             supportsRounds() ? session::Profile::legacyCapacity :
                                                1U;
        // A card read still owed after a busy refusal decides the destination; a Start before its
        // reply would send a card-less board round to the missing board card.
        return count > 0 && count <= limit && canMutate() && snapshot_.session != UINT32_MAX &&
               state() != uart::State::running && state() != uart::State::finalizing &&
               scanState_ != uart::ScanState::running &&
               !(supportsSelfTest_ && cardState_ == BoardCard::reading);
    }

    bool scan(uint32_t now) {
        if(!supportsScan_ || !canMutate() || state() == uart::State::running ||
           state() == uart::State::finalizing || scanState_ == uart::ScanState::running) {
            return false;
        }
        scanResults_.clear();
        scanExpectedCount_ = 0;
        scanState_ = uart::ScanState::running;
        request(Request::scan, now);
        return true;
    }

    bool cancelScan(uint32_t now) {
        if(scanState_ != uart::ScanState::running || link_ != Link::ready) {
            return false;
        }
        if(pending_ == Request::scan) {
            cancelScanPending_ = true;
        } else if(pending_ != Request::scan_stop && canMutate()) {
            request(Request::scan_stop, now);
        }
        return true;
    }

    bool canStop() const {
        return canMutate() &&
               (state() == uart::State::running || (state() == uart::State::finalizing &&
                                                    round().next() + 1 < round().profile.size()));
    }

    bool start(const session::Target& target, uint32_t now) {
        session::Profile profile;
        return profile.add(target) && start(profile, now);
    }

    bool start(
        const session::Profile& profile,
        uint32_t now,
        uint8_t modeId = 0,
        uint8_t dest = uart::captureDestBoard) {
        if(!canStart(profile.size())) {
            return false;
        }
        requestedProfile_ = profile;
        requestedMode_ = modeId;
        requestedDest_ = dest;
        // A new round starts with no pulled captures recorded for its journal.
        for(size_t index = 0; index < session::Profile::capacity; ++index) {
            pulledSizes_[index] = 0;
        }
        request(Request::start, now, &requestedProfile_);
        return true;
    }

    bool stop(const uart::VisitId& expected, uint32_t now) {
        if(!canStop() || !expected.matches(visitId())) {
            return false;
        }
        request(Request::stop, now);
        return true;
    }

    void refresh(uint32_t now) {
        // A new read can replace an old read. Keep any command already on the wire.
        if(!mutationPending()) {
            pending_ = Request::none;
        }
        rejected_ = Request::none;
        link_ = Link::connecting;
        wait_ = {now, 0};
    }

    void transportLost(uint32_t now) {
        reconnect(Link::lost, now);
    }

    // The self-test and the card read both mount the board microSD inline, so their replies get a
    // longer deadline than a plain read.
    uint32_t replyDeadline() const {
        if(pending_ == Request::selftest) {
            return selfTestTimeoutMs;
        }
        return pending_ == Request::card ? cardTimeoutMs : requestTimeoutMs;
    }

    void poll(uint32_t now) {
        if(pending_ != Request::none) {
            if(now - sentAt_ < replyDeadline()) {
                return;
            }
            // A read without a usable reply must not drop the link, or a board that answers in an
            // unknown form would never reach a status read.
            if(pending_ == Request::firmware) {
                firmwareState_ = BoardFirmware::unknown;
                pending_ = Request::none;
                wait_ = {now, 0};
            } else if(pending_ == Request::modes) {
                // A modes timeout keeps the link up and leaves the choice pending; the status poll
                // runs next (modesTried_ stays set) and modes retries after it.
                pending_ = Request::none;
                wait_ = {now, 0};
            } else if(pending_ == Request::card) {
                cardState_ = BoardCard::none;
                pending_ = Request::none;
                wait_ = {now, 0};
            } else if(pending_ == Request::selftest) {
                selfTestRun_ = SelfTestRun::failed;
                pending_ = Request::none;
                wait_ = {now, 0};
            } else {
                transportLost(now);
            }
            return;
        }
        if(now - wait_.since >= wait_.duration) {
            if(boot_ == 0) {
                request(Request::hello, now);
            } else if(firmwareState_ == BoardFirmware::reading) {
                request(Request::firmware, now);
            } else if(supportsSelfTest_ && cardState_ == BoardCard::reading && !cardDeferred_) {
                request(Request::card, now);
            } else if(selfTestPending_) {
                selfTestPending_ = false;
                request(Request::selftest, now);
            } else if(cancelScanPending_) {
                cancelScanPending_ = false;
                request(Request::scan_stop, now);
            } else if(scanState_ == uart::ScanState::running) {
                request(Request::scan_read, now);
            } else if(pull_ == Pull::draining) {
                request(Request::capture_read, now);
            } else if(pull_ == Pull::acking) {
                request(Request::capture_ack, now);
            } else if(supportsCaptureModes_ && modesPending_ && !modesTried_) {
                // One modes attempt per cycle, then the status poll clears modesTried_, so a board
                // that keeps failing modes cannot starve the status poll.
                modesTried_ = true;
                request(Request::modes, now);
            } else {
                request(Request::status, now);
            }
        }
    }

    void receive(uart::TimedByte input) {
        const uint8_t byte = input.value;
        if(byte == '!') {
            line_[0] = '!';
            length_ = 1;
            return;
        }
        if(length_ == 0) {
            return;
        }
        if(length_ >= sizeof(line_) - 1 || (byte != '\n' && (byte < ' ' || byte > '~'))) {
            length_ = 0;
            return;
        }
        line_[length_++] = static_cast<char>(byte);
        if(byte == '\n') {
            line_[length_] = '\0';
            length_ = 0;
            handleReply(input.timeMs);
        }
    }

private:
    // The Flipper-card pull: not pulling, draining chunks over capture_read, or sending capture_ack.
    enum class Pull {
        idle,
        draining,
        acking
    };
    static constexpr const char* capturesDir = APP_DATA_PATH("captures");
    static constexpr const char* partPath = APP_DATA_PATH("captures/pull.part");
    static constexpr const char* journalPartPath = APP_DATA_PATH("captures/session.log.part");

    // One formatted line of the Flipper-side session journal, terminator included.
    static constexpr size_t journalLineCapacity = 200;
    static constexpr uint32_t requestTimeoutMs = 900;
    // The board runs the self-test inline (microSD mount, radio, a short probe, a test write), so
    // its reply can take a few seconds; give it a wider deadline than a plain read.
    static constexpr uint32_t selfTestTimeoutMs = 4000;
    // The board answers a card read only after an inline microSD mount. With no card, the mount
    // fails after about 1050 ms on the bench Devboard, past requestTimeoutMs. A card read cut off
    // there leaves the card state unknown, and the round then goes to the missing board card.
    static constexpr uint32_t cardTimeoutMs = 3000;
    static constexpr uint32_t reconnectMs = 300;
    static constexpr uint32_t pollMs = 350;

    bool mutationPending() const {
        return pending_ == Request::start || pending_ == Request::stop ||
               pending_ == Request::scan || pending_ == Request::scan_stop ||
               pending_ == Request::capture_ack;
    }

    bool canMutate() const {
        return link_ == Link::ready && !mutationPending() &&
               mutationHighWater_ < uart::readRequestBit - 1;
    }

    void reconnect(Link reason, uint32_t now) {
        boot_ = 0;
        // Another boot can run other firmware, so read the version again after the next hello.
        if(firmwareState_ != BoardFirmware::none) {
            firmwareState_ = BoardFirmware::reading;
            firmware_[0] = '\0';
        }
        if(scanState_ == uart::ScanState::running) {
            scanState_ = uart::ScanState::error;
        }
        cancelScanPending_ = false;
        modesTried_ = false;
        cardState_ = BoardCard::none;
        cardDeferred_ = false;
        selfTestPending_ = false;
        selfTestRun_ = SelfTestRun::idle;
        // Drop a partial pull: a fresh round_status_mode restarts it from the seal the board still
        // holds. The pulled-slot marker stays, so a slot already acked is not pulled again.
        dropPartialPull();
        pull_ = Pull::idle;
        link_ = reason;
        pending_ = Request::none;
        length_ = 0;
        wait_ = {now, reconnectMs};
    }

    template <size_t width>
    static char* hex(char* output, uint64_t value) {
        constexpr char digits[] = "0123456789abcdef";
        for(size_t i = width; i > 0; --i) {
            output[i - 1] = digits[value & 0x0fU];
            value >>= 4U;
        }
        return output + width;
    }

    // The status read verb by the board's features. With bit 5 every round status comes from
    // round_status_mode, Beacon included.
    const char* statusVerb() const {
        if(supportsCaptureModes_) {
            return "round_status_mode";
        }
        if(supportsRoundDetail_) {
            return "round_status_detail";
        }
        if(supportsJournal_) {
            return "round_status_log";
        }
        return supportsRounds_ ? "round_status" : "status";
    }

    // The verb for a request, with its scope, and the expects flags it sets for reply validation.
    const char* verbFor(Request kind, uint64_t id, uint32_t& scope) {
        expectsRound_ = false;
        expectsJournal_ = false;
        expectsMode_ = false;
        scope = 0;
        switch(kind) {
        case Request::start:
            scope = snapshot_.session + 1U;
            expectsRound_ = supportsRounds_;
            return expectsRound_ ? "round" : "start";
        case Request::stop:
            scope = snapshot_.session;
            expectsRound_ = supportsRounds_;
            return expectsRound_ ? "round_stop" : "stop";
        case Request::scan:
            scanId_ = id;
            return "scan";
        case Request::scan_read:
            return "scan_read";
        case Request::scan_stop:
            return "scan_stop";
        case Request::firmware:
            return "firmware";
        case Request::modes:
            return "modes";
        case Request::card:
            return "card";
        case Request::selftest:
            return "selftest";
        case Request::capture_read:
            scope = snapshot_.session;
            return "capture_read";
        case Request::capture_ack:
            scope = snapshot_.session;
            return "capture_ack";
        case Request::status:
            expectsRound_ = supportsRounds_;
            expectsJournal_ = supportsJournal_;
            expectsMode_ = supportsCaptureModes_;
            return statusVerb();
        default:
            return "hello";
        }
    }

    void sendFrame(Request kind, const char* verb, const session::Profile* profile) {
        char frame[uart::frameCapacity + 1];
        char* out = frame;
        *out++ = '@';
        out = hex<2>(out, uart::version);
        *out++ = ' ';
        out = hex<16>(out, key_.boot);
        *out++ = ' ';
        out = hex<16>(out, key_.request);
        *out++ = ' ';
        out = hex<8>(out, key_.scope);
        *out++ = ' ';
        const size_t verbLength = strlen(verb);
        memcpy(out, verb, verbLength);
        out += verbLength;
        if(kind == Request::scan_read || kind == Request::scan_stop) {
            *out++ = ' ';
            out = hex<16>(out, scanId_);
        }
        if(kind == Request::scan_read) {
            *out++ = ' ';
            out = hex<2>(out, scanResults_.size());
        }
        if(kind == Request::capture_read) {
            *out++ = ' ';
            out = hex<4>(out, pullOffset_);
        }
        if(kind == Request::capture_ack) {
            *out++ = ' ';
            out = hex<2>(out, pullSlot_);
            const char* verdict = pullOk_ ? " ok" : " err";
            const size_t verdictLength = strlen(verdict);
            memcpy(out, verdict, verdictLength);
            out += verdictLength;
        }
        for(size_t index = 0; profile != nullptr && index < profile->size(); ++index) {
            const auto& target = (*profile)[index];
            *out++ = ' ';
            out = hex<12>(out, session::addressValue(target));
            *out++ = ' ';
            out = hex<2>(out, target.channel);
        }
        // A non-Beacon round carries a mode <id> tail; Beacon (0) keeps the plain round line.
        if(kind == Request::start && expectsRound_ && requestedMode_ != 0) {
            const char marker[] = " mode ";
            memcpy(out, marker, sizeof(marker) - 1);
            out += sizeof(marker) - 1;
            out = hex<2>(out, requestedMode_);
        }
        // A Flipper-destination round carries a dest <1> tail; the board default (0) is omitted, so
        // a board round keeps the plain line and a pre-bit-7 board is unchanged.
        if(kind == Request::start && expectsRound_ && requestedDest_ != uart::captureDestBoard) {
            const char marker[] = " dest ";
            memcpy(out, marker, sizeof(marker) - 1);
            out += sizeof(marker) - 1;
            out = hex<1>(out, requestedDest_);
        }
        *out++ = '\n';
        send_(context_, frame, static_cast<size_t>(out - frame));
    }

    void request(Request kind, uint32_t now, const session::Profile* profile = nullptr) {
        pending_ = kind;
        sentAt_ = now;
        const bool mutation = mutationPending();
        const auto id = mutation ? ++mutationHighWater_ : nextNonce();
        if(mutation) {
            rejected_ = Request::none;
        }
        uint32_t scope = 0;
        const char* verb = verbFor(kind, id, scope);
        key_ = {boot_, id, scope};
        sendFrame(kind, verb, profile);
    }

    uint64_t nextNonce() {
        nonce_ = (nonce_ + 1) & ~uart::readRequestBit;
        return nonce_ | uart::readRequestBit;
    }

    void handleReply(uint32_t now) {
        uart::Reply reply;
        if(pending_ == Request::none || !uart::readReply(line_, reply) ||
           !uart::matchesReplyKey(reply.envelope.key, key_)) {
            return;
        }
        // Match the deadline poll() waits, or a slow reply that arrives after requestTimeoutMs
        // would match the key and then drop the link, discarding the result.
        if(now - sentAt_ >= replyDeadline()) {
            transportLost(now);
            return;
        }
        if(reply.envelope.wireVersion != uart::version ||
           reply.code == uart::Code::unsupported_version) {
            reconnect(Link::incompatible, now);
            return;
        }
        if(reply.code == uart::Code::wrong_boot) {
            transportLost(now);
            return;
        }
        if(pending_ == Request::hello) {
            acceptHello(reply, now);
            return;
        }
        routeReply(reply, now);
    }

    void acceptHello(const uart::Reply& reply, uint32_t now) {
        if(reply.hasFirmware) {
            return;
        }
        if(reply.code != uart::Code::ok || (reply.features & uart::passiveVisitFeature) == 0) {
            reconnect(Link::incompatible, now);
            return;
        }
        supportsRounds_ = (reply.features & uart::passiveRoundFeature) != 0;
        supportsScan_ = supportsRounds_ && (reply.features & uart::scanFeature) != 0;
        supportsRoundDetail_ = supportsRounds_ && (reply.features & uart::roundDetailFeature) != 0;
        supportsJournal_ = supportsRounds_ && (reply.features & uart::sessionJournalFeature) != 0;
        supportsCaptureModes_ = supportsRounds_ &&
                                (reply.features & uart::captureModeFeature) != 0;
        if(supportsCaptureModes_) {
            // Read the mode list again for this boot; keep any stored list and the choice.
            modesPending_ = true;
            modesTried_ = false;
        } else {
            boardModeCount_ = 0;
            modesPending_ = false;
        }
        supportsSelfTest_ = (reply.features & uart::selfTestFeature) != 0;
        // The pull follows the dest marker of round_status_mode, a bit-5 read, so bit 7 without bit
        // 5 cannot work: such a board keeps the board card.
        supportsFlipperCapture_ = supportsCaptureModes_ &&
                                  (reply.features & uart::flipperCaptureFeature) != 0;
        if(supportsFlipperCapture_ && firmwareState_ == BoardFirmware::none) {
            // The Flipper-side journal records the board firmware version.
            requestFirmware();
        }
        // Read the microSD state once for this boot; the self-test waits for the operator.
        cardState_ = supportsSelfTest_ ? BoardCard::reading : BoardCard::none;
        cardDeferred_ = false;
        selfTestRun_ = SelfTestRun::idle;
        selfTestPending_ = false;
        boot_ = reply.envelope.key.boot;
        if(boot_ != mutationBoot_) {
            mutationBoot_ = boot_;
            mutationHighWater_ = 0;
            rejected_ = Request::none;
        }
        rememberMutation(reply.lastMutation);
        pending_ = Request::none;
        link_ = Link::connecting;
        wait_ = {now, 0};
    }

    void routeReply(const uart::Reply& reply, uint32_t now) {
        if(pending_ == Request::firmware) {
            acceptFirmware(reply, now);
        } else if(pending_ == Request::modes) {
            acceptModes(reply, now);
        } else if(pending_ == Request::card) {
            acceptCard(reply, now);
        } else if(pending_ == Request::selftest) {
            acceptSelfTest(reply, now);
        } else if(
            pending_ == Request::scan || pending_ == Request::scan_read ||
            pending_ == Request::scan_stop) {
            acceptScan(reply, now);
        } else if(pending_ == Request::capture_read) {
            acceptCaptureRead(reply, now);
        } else if(pending_ == Request::capture_ack) {
            acceptCaptureAck(reply, now);
        } else {
            acceptStatus(reply, now);
        }
    }

    void acceptCard(const uart::Reply& reply, uint32_t now) {
        if(reply.hasRound || reply.hasJournal || reply.hasScan || reply.hasFirmware ||
           reply.hasCard != (reply.code == uart::Code::ok)) {
            return;
        }
        // A busy board (a scan or a round runs) mounts no card: read again once the board is idle,
        // or an unknown state sends the next round to a missing board card. Any other refusal
        // leaves the state unknown for this boot; the link stays up.
        if(reply.code == uart::Code::busy) {
            cardDeferred_ = true;
        } else {
            cardState_ = !reply.hasCard ? BoardCard::none :
                         reply.card     ? BoardCard::present :
                                          BoardCard::absent;
        }
        rememberMutation(reply.lastMutation);
        pending_ = Request::none;
        wait_ = {now, 0};
    }

    void acceptSelfTest(const uart::Reply& reply, uint32_t now) {
        if(reply.hasRound || reply.hasJournal || reply.hasScan || reply.hasFirmware ||
           reply.hasSelfTest != (reply.code == uart::Code::ok)) {
            return;
        }
        if(reply.hasSelfTest) {
            selfTest_ = reply.selfTest;
            selfTestRun_ = SelfTestRun::done;
            // The microSD check mounts the card again, so its result replaces the connect-time
            // state: the destination follows what Test board just showed.
            if(reply.selfTest.sd == uart::CheckResult::pass) {
                cardState_ = BoardCard::present;
                cardDeferred_ = false;
            } else if(reply.selfTest.sd == uart::CheckResult::fail) {
                cardState_ = BoardCard::absent;
                cardDeferred_ = false;
            }
        } else {
            // A refusal, a busy board, or an older board: report the run as failed.
            selfTestRun_ = SelfTestRun::failed;
        }
        rememberMutation(reply.lastMutation);
        pending_ = Request::none;
        wait_ = {now, 0};
    }

    void acceptFirmware(const uart::Reply& reply, uint32_t now) {
        if(reply.hasRound || reply.hasJournal || reply.hasScan ||
           reply.hasFirmware != (reply.code == uart::Code::ok)) {
            return;
        }
        // An older board does not know the read and answers bad_request. Any other refusal also
        // leaves the version unknown for this boot; the link stays up either way.
        if(reply.hasFirmware) {
            memcpy(firmware_, reply.firmware, sizeof(firmware_));
            firmwareState_ = BoardFirmware::known;
        } else {
            firmwareState_ = BoardFirmware::unknown;
        }
        rememberMutation(reply.lastMutation);
        pending_ = Request::none;
        wait_ = {now, 0};
    }

    void acceptModes(const uart::Reply& reply, uint32_t now) {
        // Only an ok reply that carries the modes list, and nothing else, updates the stored list.
        // Any other reply keeps the link up and leaves the choice pending for the next retry.
        if(reply.code == uart::Code::ok && reply.hasModes && !reply.hasRound &&
           !reply.hasJournal && !reply.hasScan && !reply.hasFirmware && !reply.hasMode) {
            boardModeCount_ = reply.modeCount;
            for(size_t index = 0; index < reply.modeCount && index < sizeof(boardModeIds_);
                ++index) {
                boardModeIds_[index] = reply.modeIds[index];
            }
            modesPending_ = false;
        }
        rememberMutation(reply.lastMutation);
        pending_ = Request::none;
        wait_ = {now, 0};
    }

    void acceptScan(const uart::Reply& reply, uint32_t now) {
        using uart::ScanState;
        if(reply.hasRound || reply.hasJournal || reply.hasFirmware ||
           (reply.code == uart::Code::ok &&
            (reply.hasScan != (pending_ == Request::scan_read) ||
             (mutationPending() && reply.lastMutation != key_.request)))) {
            return;
        }
        rememberMutation(reply.lastMutation);
        if(reply.code != uart::Code::ok) {
            scanState_ = ScanState::error;
        } else if(pending_ == Request::scan_stop) {
            scanState_ = ScanState::idle;
        } else if(pending_ == Request::scan_read && !cancelScanPending_) {
            collectScan(reply.scan);
        }
        pending_ = Request::none;
        if(scanState_ != ScanState::running) {
            cancelScanPending_ = false;
        }
        wait_ = {
            now,
            reply.hasScan && reply.scan.state == ScanState::running && !cancelScanPending_ ?
                pollMs :
                0};
    }

    void collectScan(const uart::ScanReply& result) {
        using uart::ScanState;
        if(result.state == ScanState::running && scanExpectedCount_ == 0) {
            return;
        }
        if(result.state != ScanState::complete || result.index != scanResults_.size() ||
           (scanExpectedCount_ != 0 && result.count != scanExpectedCount_)) {
            scanState_ = ScanState::error;
            return;
        }
        scanExpectedCount_ = result.count;
        if(result.count != 0 &&
           !scanResults_.add(result.entry.target, result.entry.name, result.entry.nameSize)) {
            scanState_ = ScanState::error;
        } else if(scanResults_.size() == result.count) {
            scanState_ = ScanState::complete;
        }
    }

    static bool validSnapshot(const uart::Reply& reply) {
        using uart::Outcome;
        using uart::State;
        if((reply.session == 0) != (reply.state == State::idle)) {
            return false;
        }
        switch(reply.state) {
        case State::idle:
        case State::running:
        case State::finalizing:
            return reply.outcome == Outcome::none;
        case State::complete:
        case State::stopped:
            return reply.outcome == Outcome::saved || reply.outcome == Outcome::not_observed;
        case State::error:
            return reply.outcome == Outcome::radio_error ||
                   reply.outcome == Outcome::storage_error;
        }
        return false;
    }

    static bool validRound(const uart::Reply& reply) {
        using uart::Outcome;
        using uart::State;
        const auto& roundStatus = reply.round;
        const size_t count = roundStatus.profile.size();
        const size_t next = roundStatus.next();
        if((count == 0) != (reply.state == State::idle) ||
           (roundStatus.interruption == uart::VisitInterruption::yes &&
            (reply.state != State::stopped || next == 0 ||
             roundStatus.results[next - 1] != Outcome::not_observed))) {
            return false;
        }
        bool saved = false;
        for(size_t index = 0; index < count; ++index) {
            const auto result = roundStatus.results[index];
            if(index >= next) {
                if(result != Outcome::none) {
                    return false;
                }
            } else if(reply.state == State::error && index + 1 == next) {
                if(result != reply.outcome) {
                    return false;
                }
            } else if(
                result == Outcome::saved ||
                (reply.hasMode && result == Outcome::absence_confirmed)) {
                // Only a round_status_mode reply (the mode marker) may carry digit 5; it counts as
                // a success, as the board reports a confirmed absence for a future absence mode.
                saved = true;
            } else if(result != Outcome::not_observed) {
                return false;
            }
        }
        switch(reply.state) {
        case State::idle:
            return true;
        case State::running:
        case State::finalizing:
            return next < count;
        case State::error:
            return next > 0;
        case State::complete:
        case State::stopped:
            return next > 0 && (reply.state == State::stopped || next == count) &&
                   reply.outcome == (saved ? Outcome::saved : Outcome::not_observed);
        }
        return false;
    }

    bool consistentRound(const uart::Reply& reply) const {
        if(pending_ == Request::start && !requestedProfile_.matches(reply.round.profile)) {
            return false;
        }
        if(!snapshot_.hasRound || snapshot_.envelope.key.boot != reply.envelope.key.boot ||
           snapshot_.session != reply.session) {
            return true;
        }

        using uart::State;
        const bool finished = state() == State::complete || state() == State::stopped ||
                              state() == State::error;
        if(!round().profile.matches(reply.round.profile) || (finished && state() != reply.state)) {
            return false;
        }
        // With bit 5 a round or round_stop reply carries the old per-point encoding, which the
        // round_status_mode snapshot may differ from (e.g. a confirmed absence is 1 there and 5
        // here), so skip the per-point comparison; round_status_mode fills the results.
        if(supportsCaptureModes_ && (pending_ == Request::start || pending_ == Request::stop)) {
            return true;
        }
        for(size_t index = 0; index < round().profile.size(); ++index) {
            const auto result = round().results[index];
            if((finished || result != uart::Outcome::none) &&
               result != reply.round.results[index]) {
                return false;
            }
        }
        return true;
    }

    // Store the reply as the snapshot. With bit 5, a round or round_stop reply carries the old
    // per-point encoding in its aps, so for the same round keep the point results and the reported
    // mode from the last round_status_mode poll and take only the state, outcome, and profile.
    void acceptSnapshot(const uart::Reply& reply) {
        const bool fromRoundMutation = pending_ == Request::start || pending_ == Request::stop;
        // Merge only within one round: the same boot and session. A new Start reuses the previous
        // profile but is a new session, so it must not inherit the old round's mode or digit-5
        // results; it takes the fresh reply whole.
        const bool sameRound = snapshot_.hasRound &&
                               snapshot_.envelope.key.boot == reply.envelope.key.boot &&
                               snapshot_.session == reply.session;
        if(supportsCaptureModes_ && fromRoundMutation && sameRound &&
           snapshot_.round.profile.matches(reply.round.profile)) {
            uart::Reply merged = reply;
            for(size_t index = 0; index < reply.round.profile.size(); ++index) {
                // Keep a confirmed absence (digit 5), which the round/round_stop encoding cannot
                // carry; take every other point result, and the state and outcome, from the reply.
                if(snapshot_.round.results[index] == uart::Outcome::absence_confirmed) {
                    merged.round.results[index] = uart::Outcome::absence_confirmed;
                }
            }
            merged.hasMode = snapshot_.hasMode;
            merged.mode = snapshot_.mode;
            snapshot_ = merged;
        } else {
            snapshot_ = reply;
        }
    }

    void acceptStatus(const uart::Reply& reply, uint32_t now) {
        const bool mutation = mutationPending();
        if(reply.code != uart::Code::ok) {
            if(!mutation) {
                transportLost(now);
                return;
            }
            rejected_ = pending_;
            pending_ = Request::none;
            link_ = Link::connecting;
            wait_ = {now, 0};
            return;
        }
        // round_status_mode carries the interrupted marker too, so a bit-5 status read expects it.
        const bool expectsDetail = pending_ == Request::status &&
                                   (supportsRoundDetail_ || supportsCaptureModes_);
        const bool hasDetail = reply.round.interruption != uart::VisitInterruption::unknown;
        if(!validSnapshot(reply) || reply.hasScan || reply.hasFirmware ||
           reply.hasRound != expectsRound_ || reply.hasJournal != expectsJournal_ ||
           hasDetail != expectsDetail || reply.hasMode != expectsMode_ ||
           (reply.hasRound && (!validRound(reply) || !consistentRound(reply))) ||
           (mutation && (reply.session != key_.scope || reply.lastMutation != key_.request))) {
            return;
        }
        // The board marks a Flipper round only while it runs or finalizes, so remember it for the
        // journal its terminal status triggers. The accepted Start also names it, for a round that
        // ends between two polls.
        if((pending_ == Request::start && requestedDest_ == uart::captureDestFlipper) ||
           (reply.hasDest && reply.dest == uart::captureDestFlipper)) {
            flipperRoundValid_ = true;
            flipperRoundBoot_ = reply.envelope.key.boot;
            flipperRoundSession_ = reply.session;
        }
        acceptSnapshot(reply);
        rememberMutation(reply.lastMutation);
        if(!mutation) {
            link_ = Link::ready;
        }
        if(cardDeferred_ && boardIdle()) {
            cardDeferred_ = false;
        }
        // The status poll ran this cycle; let the next cycle retry a still-pending modes read.
        modesTried_ = false;
        pending_ = Request::none;
        wait_ = {now, link_ == Link::ready ? pollMs : 0};
        maybeStartPull(now);
        maybeWriteJournal();
    }

    // Write the Flipper-side session journal once a Flipper-destination round reaches a terminal
    // state. The board writes no journal for a dest-1 round, so this is the only record of its
    // captures. Written once per session; a re-poll of the same finished round does not rewrite it.
    void maybeWriteJournal() {
        if(storage_ == nullptr || !supportsFlipperCapture_ || !flipperRoundValid_ ||
           flipperRoundBoot_ != boot_ || flipperRoundSession_ != snapshot_.session) {
            return;
        }
        const uart::State roundState = snapshot_.state;
        if(roundState != uart::State::complete && roundState != uart::State::stopped &&
           roundState != uart::State::error) {
            return;
        }
        if(journalValid_ && journalBoot_ == boot_ && journalSession_ == snapshot_.session) {
            return;
        }
        journalValid_ = true;
        journalBoot_ = boot_;
        journalSession_ = snapshot_.session;
        withdrawUnsavedCaptures();
        // One attempt per session: a fault on a full or pulled card does not retry on every poll,
        // and journalState() reports it as failed.
        journalFailed_ = !writeSessionJournal();
    }

    bool writeSessionJournal() {
        const FS_Error dir = storage_common_mkdir(storage_, capturesDir);
        if(dir != FSE_OK && dir != FSE_EXIST) {
            return false;
        }
        char finalPath[64];
        buildJournalPath(finalPath);
        // Keep a journal already there. Firmware from before the marker fix also marks a finished
        // round dest 1, so an app relaunched after it would write one with no pulled sizes over
        // the journal of the client that pulled the round; rename overwrites, so check first.
        if(storage_common_exists(storage_, finalPath)) {
            return true;
        }
        File* file = storage_file_alloc(storage_);
        if(!storage_file_open(file, journalPartPath, FSAM_WRITE, FSOM_CREATE_ALWAYS)) {
            storage_file_free(file);
            return false;
        }
        const size_t count = snapshot_.round.profile.size();
        const char* firmwareName = firmware_[0] != '\0' ? firmware_ : "unknown";
        char line[journalLineCapacity];
        int header = snprintf(
            line,
            sizeof(line),
            "format=airrounds-session-flipper-v1 dest=flipper\n"
            "firmware=%s app=%s mode=%02x protocol=%02x\n"
            "boot=%016" PRIx64 " session=%08" PRIx32 " state=%s outcome=%s points=%u\n",
            firmwareName,
            appVersion_,
            static_cast<unsigned>(snapshot_.mode),
            static_cast<unsigned>(uart::version),
            boot_,
            snapshot_.session,
            uart::wireName(snapshot_.state),
            uart::wireName(snapshot_.outcome),
            static_cast<unsigned>(count));
        bool ok = writeJournalChunk(file, line, header);
        for(size_t index = 0; ok && index < count; ++index) {
            const auto& target = snapshot_.round.profile[index];
            const uart::Outcome result = snapshot_.round.results[index];
            char name[64];
            const char* pcap = "-";
            if(result == uart::Outcome::saved) {
                buildCaptureName(name, index, count);
                pcap = name + sizeof(APP_DATA_PATH("captures/")) - 1;
            }
            const int written = snprintf(
                line,
                sizeof(line),
                "point=%u bssid=%012" PRIx64 " channel=%u outcome=%s verified_file_size=%" PRIu32
                " pcap=%s\n",
                static_cast<unsigned>(index + 1),
                session::addressValue(target),
                static_cast<unsigned>(target.channel),
                uart::wireName(result),
                pulledSizes_[index],
                pcap);
            ok = ok && writeJournalChunk(file, line, written);
        }
        ok = storage_file_sync(file) && ok;
        if(!storage_file_close(file)) {
            ok = false;
        }
        storage_file_free(file);
        if(ok) {
            return publishJournal(finalPath);
        }
        storage_common_remove(storage_, journalPartPath);
        return false;
    }

    static bool writeJournalChunk(File* file, const char* text, int length) {
        if(length <= 0 || static_cast<size_t>(length) >= journalLineCapacity) {
            return false;
        }
        const size_t wrote = storage_file_write(
            file, reinterpret_cast<const uint8_t*>(text), static_cast<size_t>(length));
        return wrote == static_cast<size_t>(length);
    }

    void buildJournalPath(char* finalPath) const {
        const char prefix[] = APP_DATA_PATH("captures/session-");
        memcpy(finalPath, prefix, sizeof(prefix) - 1);
        char* cursor = finalPath + sizeof(prefix) - 1;
        cursor = hex<16>(cursor, boot_);
        *cursor++ = '-';
        cursor = hex<8>(cursor, snapshot_.session);
        const char suffix[] = ".log";
        memcpy(cursor, suffix, sizeof(suffix));
    }

    bool publishJournal(const char* finalPath) {
        if(storage_common_rename(storage_, journalPartPath, finalPath) == FSE_OK) {
            return true;
        }
        storage_common_remove(storage_, journalPartPath);
        return false;
    }

    // A point the board did not save keeps no published capture: its ok ack may have been lost
    // with the link while the board's pull deadline expired, so the board recorded a storage error.
    void withdrawUnsavedCaptures() {
        const size_t count = snapshot_.round.profile.size();
        for(size_t index = 0; index < count && index < session::Profile::capacity; ++index) {
            if(pulledSizes_[index] == 0 ||
               snapshot_.round.results[index] == uart::Outcome::saved) {
                continue;
            }
            char path[64];
            buildCaptureName(path, index, count);
            storage_common_remove(storage_, path);
            pulledSizes_[index] = 0;
        }
    }

    // The slot the board names for the finalizing point: 0 for a single-target round, else the
    // one-based point index, matching the board's captureSlot().
    unsigned captureSlot() const {
        return snapshot_.round.profile.size() == 1 ?
                   0U :
                   static_cast<unsigned>(snapshot_.round.next() + 1);
    }

    // Start a Flipper-card pull when a bit-7 board finalizes a dest-1 point whose capture this client
    // has not yet resolved. A card that cannot stage the file goes straight to an err ack, so the
    // board fails the point now rather than after its own pull deadline.
    void maybeStartPull(uint32_t now) {
        if(pull_ != Pull::idle || storage_ == nullptr || !supportsFlipperCapture_ ||
           snapshot_.state != uart::State::finalizing || !snapshot_.hasDest ||
           snapshot_.dest != uart::captureDestFlipper) {
            return;
        }
        const unsigned slot = captureSlot();
        if(pulledValid_ && pulledBoot_ == boot_ && pulledSession_ == snapshot_.session &&
           pulledSlot_ == slot) {
            return;
        }
        pullSlot_ = slot;
        if(beginPull()) {
            pull_ = Pull::draining;
        } else {
            pullOk_ = false;
            pull_ = Pull::acking;
        }
        wait_ = {now, 0};
    }

    bool beginPull() {
        const FS_Error dir = storage_common_mkdir(storage_, capturesDir);
        if(dir != FSE_OK && dir != FSE_EXIST) {
            return false;
        }
        captureFile_.adopt(storage_file_alloc(storage_));
        if(!storage_file_open(captureFile_.get(), partPath, FSAM_WRITE, FSOM_CREATE_ALWAYS)) {
            closeCaptureFile();
            return false;
        }
        pullOffset_ = 0;
        return true;
    }

    // A capture_read reply carries one chunk or the seal, with no round fields. A non-ok reply means
    // the board no longer serves this capture, so stop retrying the slot.
    void acceptCaptureRead(const uart::Reply& reply, uint32_t now) {
        if(reply.hasRound || reply.hasScan || reply.hasFirmware || reply.hasJournal ||
           reply.hasCard || reply.hasSelfTest) {
            return;
        }
        if(reply.code != uart::Code::ok) {
            abortPull(now);
            return;
        }
        if(reply.session != snapshot_.session) {
            return;
        }
        if(reply.hasSeal) {
            finishPull(reply.sealSize, reply.sealCrc, now);
            return;
        }
        if(!reply.hasCapture || reply.captureOffset != pullOffset_ ||
           captureFile_.get() == nullptr) {
            return;
        }
        const size_t wrote =
            storage_file_write(captureFile_.get(), reply.captureData, reply.captureLength);
        if(wrote != reply.captureLength) {
            failPull(now);
            return;
        }
        pullOffset_ += static_cast<uint32_t>(reply.captureLength);
        pending_ = Request::none;
        wait_ = {now, 0};
    }

    // Close the staged file, verify its size and CRC against the seal, publish it under captures/,
    // and ack ok; any local fault acks err so the board marks the point a storage error.
    void finishPull(uint32_t size, uint32_t crc, uint32_t now) {
        File* file = captureFile_.release();
        bool ok = file != nullptr && storage_file_sync(file);
        if(file != nullptr) {
            if(!storage_file_close(file)) {
                ok = false;
            }
            storage_file_free(file);
        }
        ok = ok && pullOffset_ == size && verifyCapture(size, crc) && publishCapture();
        if(!ok) {
            storage_common_remove(storage_, partPath);
        } else {
            const unsigned index = pullSlot_ == 0 ? 0U : pullSlot_ - 1U;
            if(index < session::Profile::capacity) {
                pulledSizes_[index] = pullOffset_;
            }
        }
        pullOk_ = ok;
        pull_ = Pull::acking;
        pending_ = Request::none;
        wait_ = {now, 0};
    }

    bool verifyCapture(uint32_t size, uint32_t crc) {
        File* file = storage_file_alloc(storage_);
        bool ok = false;
        if(storage_file_open(file, partPath, FSAM_READ, FSOM_OPEN_EXISTING)) {
            CaptureReadFile reader(file);
            ok = storage::pcap::validate(reader, size, crc);
        }
        storage_file_close(file);
        storage_file_free(file);
        return ok;
    }

    bool publishCapture() {
        char finalPath[64];
        buildFinalPath(finalPath);
        // The SDK rename overwrites a stale capture of the same name.
        return storage_common_rename(storage_, partPath, finalPath) == FSE_OK;
    }

    void buildFinalPath(char* out) const {
        buildCaptureName(
            out, pullSlot_ == 0 ? 0U : pullSlot_ - 1U, snapshot_.round.profile.size());
    }

    // captures/visit-<boot>-<session>[-<slot>].pcap; the slot is added only for a multi-point round,
    // where more than one capture shares the session. slot is the one-based point index.
    void buildCaptureName(char* out, size_t index, size_t count) const {
        const char prefix[] = APP_DATA_PATH("captures/visit-");
        memcpy(out, prefix, sizeof(prefix) - 1);
        char* cursor = out + sizeof(prefix) - 1;
        cursor = hex<16>(cursor, boot_);
        *cursor++ = '-';
        cursor = hex<8>(cursor, snapshot_.session);
        if(count != 1) {
            *cursor++ = '-';
            cursor = hex<2>(cursor, static_cast<unsigned>(index + 1));
        }
        const char suffix[] = ".pcap";
        memcpy(cursor, suffix, sizeof(suffix));
    }

    void acceptCaptureAck(const uart::Reply& reply, uint32_t now) {
        if(reply.hasRound || reply.hasScan || reply.hasFirmware || reply.hasCapture ||
           reply.hasSeal || reply.session != key_.scope) {
            return;
        }
        rememberMutation(reply.lastMutation);
        // An ok ack resolves the slot; a rejected ack means the board already moved past it. Either
        // way the client stops pulling this slot and lets the status poll advance the round.
        if(pullOk_ && reply.code != uart::Code::ok) {
            // The board expired the pull and records a storage error for the point, so the
            // capture this client published is withdrawn: a failed save leaves no sealed file.
            char finalPath[64];
            buildFinalPath(finalPath);
            storage_common_remove(storage_, finalPath);
            const unsigned index = pullSlot_ == 0 ? 0U : pullSlot_ - 1U;
            if(index < session::Profile::capacity) {
                pulledSizes_[index] = 0;
            }
        }
        markPulled();
        pull_ = Pull::idle;
        pending_ = Request::none;
        wait_ = {now, 0};
    }

    // A local write or verify fault: drop the staged file and ack err so the board fails the point.
    void failPull(uint32_t now) {
        closeCaptureFile();
        storage_common_remove(storage_, partPath);
        pullOk_ = false;
        pull_ = Pull::acking;
        pending_ = Request::none;
        wait_ = {now, 0};
    }

    // The board no longer serves this capture: drop the staged file and stop pulling the slot.
    void abortPull(uint32_t now) {
        closeCaptureFile();
        storage_common_remove(storage_, partPath);
        markPulled();
        pull_ = Pull::idle;
        pending_ = Request::none;
        wait_ = {now, 0};
    }

    void markPulled() {
        pulledValid_ = true;
        pulledBoot_ = boot_;
        pulledSession_ = snapshot_.session;
        pulledSlot_ = pullSlot_;
    }

    void closeCaptureFile() {
        captureFile_.reset();
    }

    // A pull cut off by a lost link or an app exit leaves no staged file behind.
    void dropPartialPull() {
        if(captureFile_.get() != nullptr) {
            closeCaptureFile();
            storage_common_remove(storage_, partPath);
        }
    }

    // No scan runs and no round is running or finalizing, so the board answers a card read.
    bool boardIdle() const {
        return scanState_ != uart::ScanState::running && snapshot_.state != uart::State::running &&
               snapshot_.state != uart::State::finalizing;
    }

    void rememberMutation(uint64_t boardId) {
        if(boardId > mutationHighWater_) {
            mutationHighWater_ = boardId;
        }
    }

    Send send_;
    void* context_;
    uint64_t nonce_;
    uint64_t boot_ = 0;
    uint64_t mutationBoot_ = 0;
    uint64_t mutationHighWater_ = 0;
    uart::ReplyKey key_{};
    uart::Reply snapshot_;
    session::Profile requestedProfile_;
    bool supportsRounds_ = false;
    bool supportsScan_ = false;
    bool supportsRoundDetail_ = false;
    bool cancelScanPending_ = false;
    uint64_t scanId_ = 0;
    size_t scanExpectedCount_ = 0;
    uart::ScanState scanState_ = uart::ScanState::idle;
    uart::ScanList scanResults_;
    bool expectsRound_ = false;
    bool supportsJournal_ = false;
    bool expectsJournal_ = false;
    bool supportsCaptureModes_ = false;
    bool expectsMode_ = false;
    bool modesPending_ = false;
    bool modesTried_ = false;
    uint8_t requestedMode_ = 0;
    uint8_t requestedDest_ = uart::captureDestBoard;
    uint8_t boardModeCount_ = 0;
    uint8_t boardModeIds_[8]{};
    Link link_ = Link::connecting;
    Request pending_ = Request::none;
    Request rejected_ = Request::none;
    struct Delay {
        uint32_t since;
        uint32_t duration;
    };
    Delay wait_{};
    uint32_t sentAt_ = 0;
    BoardFirmware firmwareState_ = BoardFirmware::none;
    bool supportsSelfTest_ = false;
    bool supportsFlipperCapture_ = false;
    BoardCard cardState_ = BoardCard::none;
    // The board answered the card read busy; read again once a status shows it idle.
    bool cardDeferred_ = false;
    SelfTestRun selfTestRun_ = SelfTestRun::idle;
    bool selfTestPending_ = false;
    uart::SelfTest selfTest_;
    char firmware_[sizeof(uart::Reply::firmware)]{};
    char line_[uart::wireReplyCapacity]{};
    size_t length_ = 0;
    Storage* storage_ = nullptr;
    OwnedFile captureFile_;
    Pull pull_ = Pull::idle;
    uint32_t pullOffset_ = 0;
    unsigned pullSlot_ = 0;
    bool pullOk_ = false;
    bool pulledValid_ = false;
    uint64_t pulledBoot_ = 0;
    uint32_t pulledSession_ = 0;
    unsigned pulledSlot_ = 0;
    const char* appVersion_ = "";
    uint32_t pulledSizes_[session::Profile::capacity]{};
    bool journalValid_ = false;
    bool journalFailed_ = false;
    // The last round this client saw marked dest 1, by boot and session.
    bool flipperRoundValid_ = false;
    uint64_t flipperRoundBoot_ = 0;
    uint32_t flipperRoundSession_ = 0;
    uint64_t journalBoot_ = 0;
    uint32_t journalSession_ = 0;
};

} // namespace flipper
} // namespace airrounds
