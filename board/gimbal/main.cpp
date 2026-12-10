#include <GMBFamily/GimbalModel.h>
#include <McztConfig.h>
#include <PacketProtocol.h>

#include <QCoreApplication>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSocketNotifier>
#include <pcap/pcap.h>

#include <array>
#include <cmath>
#include <cstdio>
#include <memory>
#include <optional>
#include <string>
#include <unistd.h>

namespace {
void publish(const QJsonObject &message)
{
    const auto json = QJsonDocument(message).toJson(QJsonDocument::Compact);
    std::fwrite(json.constData(), 1, static_cast<std::size_t>(json.size()), stdout);
    std::fputc('\n', stdout);
    std::fflush(stdout);
}

bool useCaptureFilter(pcap_t *capture)
{
    // 只读上报，由 libpcap 在接收侧筛选型号的固定地址与端口。
    const auto filter = std::string("ip and udp and src host ") + McztConfig::deviceIPv4
        + " and dst host " + McztConfig::hostIPv4
        + " and src port " + std::to_string(McztConfig::devicePort)
        + " and dst port " + std::to_string(McztConfig::hostPort);
    bpf_program program{};
    if (pcap_compile(capture, &program, filter.c_str(), 1, PCAP_NETMASK_UNKNOWN) < 0) return false;
    const bool installed = pcap_setfilter(capture, &program) == 0;
    pcap_freecode(&program);
    return installed;
}
}

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    const auto args = app.arguments();
    const bool replay = args.size() > 1 && args[1] == "--replay";
    const int input = replay ? 2 : 1;
    if (args.size() != input + 1 && args.size() != input + 4) {
        std::fputs("Usage: lidar-gimbal [--replay] interface-or-pcap [azimuth elevation roll]\n", stderr);
        return 2;
    }

    std::optional<WorldModel> mounting;
    if (args.size() == input + 4) {
        std::array<double, 3> angles{};
        for (int i = 0; i < 3; ++i) {
            bool valid = false;
            angles[i] = args[input + i + 1].toDouble(&valid);
            if (!valid || !std::isfinite(angles[i])) {
                std::fputs("Invalid mounting angles\n", stderr);
                return 2;
            }
        }
        mounting.emplace(angles[0], angles[1], angles[2]);
    }

    const auto name = args[input].toLocal8Bit();
    char error[PCAP_ERRBUF_SIZE]{};
    std::unique_ptr<pcap_t, decltype(&pcap_close)> capture(
        replay ? pcap_open_offline(name.constData(), error)
               : pcap_open_live(name.constData(), 256, 1, 20, error), pcap_close);
    if (!capture) {
        std::fprintf(stderr, "%s\n", error);
        return 1;
    }
    if (pcap_datalink(capture.get()) != DLT_EN10MB) {
        std::fputs("MCZT capture requires Ethernet frames\n", stderr);
        return 1;
    }
    if (!useCaptureFilter(capture.get())) {
        std::fprintf(stderr, "%s\n", pcap_geterr(capture.get()));
        return 1;
    }

    auto lastTime = std::optional<qint64>{};
    const auto read = [&]() {
        pcap_pkthdr *header = nullptr;
        const unsigned char *bytes = nullptr;
        int status;
        while ((status = pcap_next_ex(capture.get(), &header, &bytes)) == 1) {
            const auto udp = PacketProtocol::UDPDataGram::matchFrom(
                {bytes, header->caplen}, PacketProtocol::LinkType::ETHERNET, PacketProtocol::EtherType::IPv4);
            if (!udp) continue;
            const auto angles = McztVocab::decodeUplink(udp->bodyView());
            if (!angles) continue;
            const qint64 time = static_cast<qint64>(header->ts.tv_sec) * 1000 + header->ts.tv_usec / 1000;
            if (lastTime && time >= *lastTime && time - *lastTime < McztConfig::angleSampleInterval.count()) continue;
            lastTime = time;
            const PanTiltModel pose((*angles)[McztVocab::SlotPan], (*angles)[McztVocab::SlotTilt]);
            QJsonObject values{{"pan", pose.pan()}, {"tilt", pose.tilt()}};
            if (mounting) {
                const auto world = WorldModel::fromOrientation(mounting->toOrientation() * pose.toOrientation());
                values.insert("azimuth", world.azimuth());
                values.insert("elevation", world.elevation());
            }
            publish({{"type", "sample"}, {"time", time}, {"values", values}});
        }
        if (status == PCAP_ERROR) std::fprintf(stderr, "%s\n", pcap_geterr(capture.get()));
        return status;
    };
    if (replay) return read() == PCAP_ERROR ? 1 : 0;

    const int descriptor = pcap_get_selectable_fd(capture.get());
    if (descriptor < 0 || pcap_setnonblock(capture.get(), 1, error) < 0) {
        std::fprintf(stderr, "Cannot wait on capture descriptor: %s\n", error);
        return 1;
    }
    QSocketNotifier ready(descriptor, QSocketNotifier::Read);
    QObject::connect(&ready, &QSocketNotifier::activated, &app, [&] {
        if (read() < 0) app.exit(1);
    });
    QSocketNotifier stop(STDIN_FILENO, QSocketNotifier::Read);
    QObject::connect(&stop, &QSocketNotifier::activated, &app, &QCoreApplication::quit);
    return app.exec();
}
