// Verifica il contratto audio dopo la rimozione del backend ASIO:
// RtAudio deve essere compilato con WASAPI e senza il backend Steinberg.
#include <rtaudio/RtAudio.h>

#include <algorithm>
#include <iostream>
#include <vector>

int main() {
    std::vector<RtAudio::Api> apis;
    RtAudio::getCompiledApi(apis);

    const bool wasapi = std::find(apis.begin(), apis.end(), RtAudio::WINDOWS_WASAPI) != apis.end();
    const bool asio = std::find(apis.begin(), apis.end(), RtAudio::WINDOWS_ASIO) != apis.end();

    if (!wasapi) std::cerr << "Backend WASAPI non compilato in RtAudio\n";
    if (asio) std::cerr << "Backend ASIO presente: RtAudio deve essere ricompilato senza la feature asio\n";
    if (!wasapi || asio) return 1;

    std::cout << "Backend audio compilati: WASAPI (ASIO disabilitato)\n";
    return 0;
}
