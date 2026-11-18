// SPDX-License-Identifier: AGPL-3.0-or-later
#include "apollo/aligner/onnx_aligner.hpp"

#include <dlfcn.h>
#include <onnxruntime_cxx_api.h>

#include <QString>

#include <algorithm>
#include <array>
#include <cstdio>
#include <map>
#include <optional>

#include <nlohmann/json.hpp>

#include "apollo/aligner/demucs.hpp"
#include "apollo/aligner/emission.hpp"
#include "apollo/services/config/atomic_file.hpp"
#include "apollo/services/exec/cancel.hpp"

namespace apollo::aligner {

namespace {

namespace fs = std::filesystem;

nlohmann::json readJson(const fs::path& file) {
    const auto text = services::readTextFile(file);
    if (!text) throw AlignFailed("missing model file " + file.string());
    try {
        return nlohmann::json::parse(*text);
    } catch (const nlohmann::json::exception& e) {
        throw AlignFailed("unreadable " + file.string() + ": " + e.what());
    }
}

// ONNX Runtime's CUDA provider is a plugin library it opens itself. The distribution's build calls into cuDNN
// without listing it as a dependency, so loading fails with an undefined symbol unless cuDNN is already loaded
// with its symbols global. Done once; the library stays loaded for the life of the process.
void preloadCudnn() {
    static const bool loaded = dlopen("libcudnn.so.9", RTLD_NOW | RTLD_GLOBAL) != nullptr;
    (void)loaded;
}

/// One loaded network. Tries CUDA first; if that provider is missing or can't start, the CPU runs it.
class Network {
public:
    Network(Ort::Env& env, const fs::path& file) {
        if (!fs::exists(file)) throw AlignFailed("missing model file " + file.string());
        const auto providers = Ort::GetAvailableProviders();
        if (std::ranges::find(providers, "CUDAExecutionProvider") != providers.end()) {
            try {
                preloadCudnn();
                Ort::SessionOptions options = baseOptions();
                Ort::CUDAProviderOptions cuda;
                cuda.Update({
                    {"device_id", "0"},
                    // Grow the GPU arena by what is asked for, not in doubling steps, so shrinking can give it back.
                    {"arena_extend_strategy", "kSameAsRequested"},
                    // The acoustic model sees a new input length for most songs; a full search per length is slow.
                    {"cudnn_conv_algo_search", "HEURISTIC"},
                    // Run 1-D convolutions as [N, C, 1, D] rather than [N, C, D, 1]. The default layout made
                    // wav2vec2's positional convolution (kernel 128, 16 groups) ask for 10 GB on some lengths.
                    {"cudnn_conv1d_pad_to_nc1d", "1"},
                    // Keep cuDNN's scratch space modest; the card is shared with the desktop.
                    {"cudnn_conv_use_max_workspace", "0"},
                });
                options.AppendExecutionProvider_CUDA_V2(*cuda);
                session_.emplace(env, file.c_str(), options);
                gpu_ = true;
            } catch (const Ort::Exception& e) {
                std::fprintf(stderr, "aligner: CUDA unavailable for %s (%s), using the CPU\n",
                             file.filename().c_str(), e.what());
            }
        }
        if (!session_) session_.emplace(env, file.c_str(), baseOptions());
        // After each run, give back the arena memory that run needed beyond what stays allocated.
        run_.AddConfigEntry("memory.enable_memory_arena_shrinkage", gpu_ ? "gpu:0" : "cpu:0");
        for (std::size_t i = 0; i < session_->GetInputCount(); ++i) {
            inputNames_.push_back(session_->GetInputNameAllocated(i, allocator_).get());
        }
        for (std::size_t i = 0; i < session_->GetOutputCount(); ++i) {
            outputNames_.push_back(session_->GetOutputNameAllocated(i, allocator_).get());
        }
    }

    bool gpu() const { return gpu_; }

    /// Runs the network on float tensors; the inputs are only read.
    std::vector<Ort::Value> run(std::span<const std::pair<std::span<const float>, std::vector<std::int64_t>>> inputs) {
        const Ort::MemoryInfo memory = Ort::MemoryInfo::CreateCpu(OrtArenaAllocator, OrtMemTypeDefault);
        std::vector<Ort::Value> tensors;
        for (const auto& [data, shape] : inputs) {
            // ONNX Runtime's C API takes a non-const pointer even for inputs it never writes.
            tensors.push_back(Ort::Value::CreateTensor<float>(memory, const_cast<float*>(data.data()), data.size(),
                                                              shape.data(), shape.size()));
        }
        std::vector<const char*> in;
        std::vector<const char*> out;
        for (const auto& name : inputNames_) in.push_back(name.c_str());
        for (const auto& name : outputNames_) out.push_back(name.c_str());
        return session_->Run(run_, in.data(), tensors.data(), tensors.size(), out.data(), out.size());
    }

private:
    static Ort::SessionOptions baseOptions() {
        Ort::SessionOptions options;
        options.SetGraphOptimizationLevel(GraphOptimizationLevel::ORT_ENABLE_ALL);
        return options;
    }

    Ort::AllocatorWithDefaultOptions allocator_;
    std::optional<Ort::Session> session_;
    Ort::RunOptions run_;
    std::vector<std::string> inputNames_;
    std::vector<std::string> outputNames_;
    bool gpu_ = false;
};

std::vector<float> copyOut(Ort::Value& value) {
    const std::size_t count = value.GetTensorTypeAndShapeInfo().GetElementCount();
    const float* data = value.GetTensorData<float>();
    return std::vector<float>(data, data + count);
}

struct Acoustic {
    std::unique_ptr<Network> network;
    Vocabulary vocab;
    bool normalise = false;
};

}  // namespace

struct OnnxAligner::Models {
    explicit Models(fs::path dir) : dir(std::move(dir)) {}

    Network& load(std::unique_ptr<Network>& slot, const std::string& name) {
        if (!slot) {
            slot = std::make_unique<Network>(env, dir / name);
            std::printf("aligner: loaded %s on the %s\n", name.c_str(), slot->gpu() ? "GPU" : "CPU");
        }
        return *slot;
    }

    Network& separator() {
        if (!demucs) {
            const nlohmann::json meta = readJson(dir / "htdemucs.json");
            shape = DemucsShape{meta.at("samplerate").get<int>(), meta.at("channels").get<int>(),
                                meta.at("segment").get<std::size_t>(), meta.at("nfft").get<std::size_t>(),
                                meta.at("hop").get<std::size_t>()};
        }
        return load(demucs, "htdemucs.onnx");
    }

    Acoustic& acoustic(const std::string& language) {
        Acoustic& model = acoustics[language];
        if (!model.network) {
            const nlohmann::json meta = readJson(dir / ("wav2vec2-" + language + ".json"));
            model.vocab.blank = meta.at("blank").get<int>();
            model.normalise = meta.at("normalizeInput").get<bool>();
            for (const auto& [text, id] : meta.at("vocab").items()) {
                const QString letter = QString::fromStdString(text);
                if (letter.size() == 1) model.vocab.ids[letter.front().unicode()] = id.get<int>();
            }
            load(model.network, "wav2vec2-" + language + ".onnx");
        }
        return model;
    }

    fs::path dir;
    // Warnings are about graph partitioning and arrive on every load; errors still reach the journal.
    Ort::Env env{ORT_LOGGING_LEVEL_ERROR, "apollo-aligner"};
    std::unique_ptr<Network> demucs;
    DemucsShape shape;
    std::map<std::string, Acoustic> acoustics;
};

OnnxAligner::OnnxAligner(std::filesystem::path modelsDir) : models_(std::make_unique<Models>(std::move(modelsDir))) {}

OnnxAligner::~OnnxAligner() = default;

std::pair<std::vector<float>, std::int64_t> OnnxAligner::vocals(const std::filesystem::path& audio) {
    if (!fs::exists(audio)) throw AlignFailed("audio not found: " + audio.string());
    Network& separator = models_->separator();
    const DemucsShape& shape = models_->shape;
    const PlanarAudio song = decodeAudio(audio, shape.rate, shape.channels);
    const auto audioMs = static_cast<std::int64_t>(song.frames * 1000 / static_cast<std::size_t>(shape.rate));

    const DemucsNetwork network = [&](std::span<const float> mix, std::span<const float> spec) {
        const std::array inputs{
            std::pair{mix, std::vector<std::int64_t>{1, shape.channels, static_cast<std::int64_t>(shape.segment)}},
            std::pair{spec, std::vector<std::int64_t>{1, 2 * shape.channels, static_cast<std::int64_t>(shape.bins()),
                                                      static_cast<std::int64_t>(shape.frames())}},
        };
        std::vector<Ort::Value> out = separator.run(inputs);
        return DemucsOutput{copyOut(out.at(0)), copyOut(out.at(1))};
    };
    const std::vector<float> vocals = separateVocals(song, shape, network, services::throwIfStopped);
    return {resample(vocals, shape.rate, 16000), audioMs};
}

AlignOutput OnnxAligner::align(const std::filesystem::path& audio, const Lyrics& lyrics, const std::string& language) {
    if (language != "en" && language != "ru") throw AlignFailed("no model for language " + language);
    try {
        const auto [vocals16k, audioMs] = vocals(audio);
        return alignVocals(vocals16k, audioMs, lyrics, language);
    } catch (const Ort::Exception& e) {
        throw AlignFailed(std::string("inference failed: ") + e.what());
    } catch (const nlohmann::json::exception& e) {
        throw AlignFailed(std::string("bad model description: ") + e.what());
    } catch (const std::bad_alloc&) {
        throw AlignFailed("out of memory");
    }
}

AlignOutput OnnxAligner::alignVocals(std::span<const float> vocals16k, std::int64_t audioMs, const Lyrics& lyrics,
                                     const std::string& language) {
    if (language != "en" && language != "ru") throw AlignFailed("no model for language " + language);
    Acoustic& acoustic = models_->acoustic(language);
    const AcousticNetwork network = [&](std::span<const float> clip) {
        const std::array inputs{std::pair{clip, std::vector<std::int64_t>{1, static_cast<std::int64_t>(clip.size())}}};
        std::vector<Ort::Value> out = acoustic.network->run(inputs);
        const auto shape = out.at(0).GetTensorTypeAndShapeInfo().GetShape();
        return Emission{static_cast<std::size_t>(shape.at(1)), static_cast<std::size_t>(shape.at(2)), copyOut(out.at(0))};
    };
    const Emission emission = computeEmission(vocals16k, acoustic.normalise, network, services::throwIfStopped);
    return toAlignOutput(timeWords(emission, audioMs, lyrics, acoustic.vocab, vocals16k));
}

}  // namespace apollo::aligner
