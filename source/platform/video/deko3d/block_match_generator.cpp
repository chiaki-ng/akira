#include "platform/video/deko3d/block_match_generator.hpp"

#include <algorithm>
#include <cstring>
#include <ranges>
#include <utility>

#include "log/log.hpp"

namespace akira::platform::deko3d {

auto BlockMatchGenerator::create(GpuHost& gpu, ShaderSource& shaders, Size picture, std::uint32_t shrink,
    std::uint32_t mostBetween)
    -> std::expected<std::unique_ptr<FrameGenerator>, Failure>
{
    std::optional<Shaders> loaded = loadShaders(gpu, shaders);
    if (!loaded)
        return std::unexpected(Failure::shader);
    std::unique_ptr<BlockMatchGenerator> made{ new BlockMatchGenerator(gpu, std::move(*loaded), shrink, mostBetween) };
    if (!made->reserve(picture))
        return std::unexpected(Failure::memory);
    made->describeTextures();
    made->writeSearchLevels();
    made->writeMoments();
    const Size motion = made->m_chosen.size;
    log::info("[FRAMEGEN] ready for {}x{}, motion at {}x{}", picture.width, picture.height, motion.width, motion.height);
    return made;
}

BlockMatchGenerator::BlockMatchGenerator(GpuHost& gpu, Shaders shaders, std::uint32_t shrink,
    std::uint32_t mostBetween)
    : m_gpu(gpu)
    , m_shaders(std::move(shaders))
    , m_shrink(shrink)
    , m_most_between(std::max(mostBetween, 1U))
    , m_queue(dk::QueueMaker{ gpu.device() }
                  .setFlags(DkQueueFlags_Graphics | DkQueueFlags_Compute | DkQueueFlags_DisableZcull)
                  .create())
{
}

BlockMatchGenerator::~BlockMatchGenerator()
{
    waitIdle();
}

void BlockMatchGenerator::waitIdle()
{
    m_queue.waitIdle();
}

auto BlockMatchGenerator::loadShaders(GpuHost& gpu, ShaderSource& source) -> std::optional<Shaders>
{
    const auto load = [&](GeneratorShader which) -> std::optional<Shader> {
        const std::optional<ShaderSource::Code> code = source.load(which);
        return code ? Shader::load(gpu, *code) : std::nullopt;
    };
    std::optional<Shader> shrink = load(GeneratorShader::Shrink);
    std::optional<Shader> search = load(GeneratorShader::Search);
    std::optional<Shader> settle = load(GeneratorShader::Settle);
    std::optional<Shader> choose = load(GeneratorShader::Choose);
    std::optional<Shader> buildLuma = load(GeneratorShader::BuildLuma);
    std::optional<Shader> buildChroma = load(GeneratorShader::BuildChroma);
    if (!shrink || !search || !settle || !choose || !buildLuma || !buildChroma)
        return std::nullopt;
    return Shaders{ .shrink = std::move(*shrink), .search = std::move(*search), .settle = std::move(*settle),
        .choose = std::move(*choose), .buildLuma = std::move(*buildLuma), .buildChroma = std::move(*buildChroma) };
}

auto BlockMatchGenerator::takeCost() -> std::optional<play::GenerationTiming::Steps>
{
    for (Job& job : m_jobs)
    {
        if (job.measured || !job.pending || job.done.wait(0) != DkResult_Success)
            continue;
        job.measured = true;
        std::array<std::uint64_t, 2 * stampCount> stamps{};
        std::memcpy(stamps.data(), job.stamps.cpuBytes().data(), sizeof(stamps));
        play::GenerationTiming::Steps steps{};
        for (std::size_t index = 0; index < steps.size(); ++index)
        {
            const std::uint64_t began = stamps[2 * index + 1];
            const std::uint64_t ended = stamps[2 * index + 3];
            if (ended < began)
                return std::nullopt;
            steps[index] = std::chrono::nanoseconds{ static_cast<std::int64_t>(dkTimestampToNs(ended - began)) };
        }
        return steps;
    }
    return std::nullopt;
}

void BlockMatchGenerator::stamp(dk::CmdBuf commands, const Job& job, std::size_t index)
{
    commands.reportCounter(DkCounter_Timestamp, job.stamps.gpuAddress() + index * stampBytes);
}

auto BlockMatchGenerator::reserveTexture(Texture& texture, DkImageFormat format, Size size) -> bool
{
    dk::ImageLayout layout;
    dk::ImageLayoutMaker{ m_gpu.device() }
        .setType(DkImageType_2D)
        .setFormat(format)
        .setDimensions(size.width, size.height, 1)
        .setFlags(DkImageFlags_UsageLoadStore)
        .initialize(layout);
    std::optional<GpuBuffer> memory
        = m_gpu.allocate(GpuBuffer::Kind::image, static_cast<std::uint32_t>(layout.getSize()), layout.getAlignment());
    if (!memory)
        return false;
    texture.memory = std::move(*memory);
    texture.image.initialize(layout, texture.memory.memblock(), texture.memory.offset());
    texture.size = size;
    texture.sampled = m_descriptor_count++;
    texture.stored = m_descriptor_count++;
    return true;
}

auto BlockMatchGenerator::reserve(Size picture) -> bool
{
    const Size motion{ .width = picture.width / m_shrink, .height = picture.height / m_shrink };
    for (std::size_t index = 0; index < levelCount; ++index)
    {
        const Size size{ .width = std::max(motion.width >> index, 1U), .height = std::max(motion.height >> index, 1U) };
        const std::uint32_t cell = index == 0 ? fineCell : coarseCell;
        const Size cells{ .width = (size.width + cell - 1) / cell, .height = (size.height + cell - 1) / cell };
        Level& level = m_levels[index];
        if (!reserveTexture(level.earlier, DkImageFormat_R8_Unorm, size)
            || !reserveTexture(level.later, DkImageFormat_R8_Unorm, size)
            || !reserveTexture(level.found, DkImageFormat_RG16_Float, cells)
            || !reserveTexture(level.settled, DkImageFormat_RG16_Float, cells))
            return false;
    }
    if (!reserveTexture(m_chosen, DkImageFormat_RG16_Float, motion))
        return false;
    for (Job& job : m_jobs)
    {
        std::optional<GpuBuffer> memory = m_gpu.allocate(GpuBuffer::Kind::data, commandBytes, DK_CMDMEM_ALIGNMENT);
        std::optional<GpuBuffer> stamps = m_gpu.allocate(GpuBuffer::Kind::data, stampCount * stampBytes, stampBytes);
        if (!memory || !stamps)
            return false;
        job.outputs.resize(m_most_between);
        for (Output& output : job.outputs)
            if (!reserveTexture(output.luma, DkImageFormat_R8_Unorm, picture)
                || !reserveTexture(output.chroma, DkImageFormat_RG8_Unorm,
                    Size{ .width = picture.width / 2, .height = picture.height / 2 }))
                return false;
        job.commandMemory = std::move(*memory);
        job.stamps = std::move(*stamps);
        job.commands = dk::CmdBufMaker{ m_gpu.device() }.create();
    }
    std::optional<GpuBuffer> descriptors = m_gpu.allocate(GpuBuffer::Kind::data,
        m_descriptor_count * sizeof(DkImageDescriptor), DK_IMAGE_DESCRIPTOR_ALIGNMENT);
    std::optional<GpuBuffer> sampler
        = m_gpu.allocate(GpuBuffer::Kind::data, sizeof(DkSamplerDescriptor), DK_SAMPLER_DESCRIPTOR_ALIGNMENT);
    std::optional<GpuBuffer> levels
        = m_gpu.allocate(GpuBuffer::Kind::data, levelCount * DK_UNIFORM_BUF_ALIGNMENT, DK_UNIFORM_BUF_ALIGNMENT);
    std::optional<GpuBuffer> moments = m_gpu.allocate(GpuBuffer::Kind::data,
        momentIndex(0, m_most_between + 1) * DK_UNIFORM_BUF_ALIGNMENT, DK_UNIFORM_BUF_ALIGNMENT);
    if (!descriptors || !sampler || !levels || !moments)
        return false;
    m_descriptors = std::move(*descriptors);
    m_sampler = std::move(*sampler);
    m_search_levels = std::move(*levels);
    m_moments = std::move(*moments);
    return true;
}

auto BlockMatchGenerator::textures() -> std::vector<std::reference_wrapper<Texture>>
{
    std::vector<std::reference_wrapper<Texture>> all{ m_chosen };
    for (Level& level : m_levels)
        all.insert(all.end(), { level.earlier, level.later, level.found, level.settled });
    for (Job& job : m_jobs)
        for (Output& output : job.outputs)
            all.insert(all.end(), { output.luma, output.chroma });
    return all;
}

void BlockMatchGenerator::describeTextures()
{
    const auto write = [this](std::uint32_t slot, const dk::ImageDescriptor& descriptor) {
        std::memcpy(m_descriptors.cpuBytes().subspan(slot * sizeof(DkImageDescriptor)).data(), &descriptor,
            sizeof(DkImageDescriptor));
    };
    for (const Texture& texture : textures())
    {
        dk::ImageDescriptor sampled;
        dk::ImageDescriptor stored;
        sampled.initialize(dk::ImageView{ texture.image });
        stored.initialize(dk::ImageView{ texture.image }, true);
        write(texture.sampled, sampled);
        write(texture.stored, stored);
    }
    for (Job& job : m_jobs)
        for (Output& output : job.outputs)
        {
            output.planes.luma.initialize(dk::ImageView{ output.luma.image });
            output.planes.chroma.initialize(dk::ImageView{ output.chroma.image });
        }
    dk::SamplerDescriptor sampler;
    sampler.initialize(dk::Sampler{}
            .setFilter(DkFilter_Linear, DkFilter_Linear, DkMipFilter_None)
            .setWrapMode(DkWrapMode_ClampToEdge, DkWrapMode_ClampToEdge));
    std::memcpy(m_sampler.cpuBytes().data(), &sampler, sizeof(DkSamplerDescriptor));
}

void BlockMatchGenerator::writeSearchLevels()
{
    for (std::size_t index = 0; index < levelCount; ++index)
    {
        const bool coarsest = index + 1 == levelCount;
        const Size size = m_levels[index].earlier.size;
        const SearchLevel level{
            .pictureSize = { static_cast<float>(size.width), static_cast<float>(size.height) },
            .spacing = static_cast<float>(index == 0 ? fineCell : coarseCell),
            .coarserScale = 2.0F,
            .reach = coarsest ? 12.0F : 2.0F,
            .smoothness = 0.0002F,
            .hasCoarser = coarsest ? 0.0F : 1.0F,
        };
        std::memcpy(m_search_levels.cpuBytes().subspan(index * DK_UNIFORM_BUF_ALIGNMENT).data(), &level, sizeof(level));
    }
}

void BlockMatchGenerator::writeMoments()
{
    for (std::uint32_t count = 1; count <= m_most_between; ++count)
        for (std::uint32_t index = 0; index < count; ++index)
        {
            const float along = static_cast<float>(index + 1) / static_cast<float>(count + 1);
            std::memcpy(m_moments.cpuBytes().subspan(momentIndex(index, count) * DK_UNIFORM_BUF_ALIGNMENT).data(), &along,
                sizeof(along));
        }
}

void BlockMatchGenerator::dispatch(dk::CmdBuf commands, const Shader& shader, std::initializer_list<std::uint32_t> sampled,
    const Texture& output)
{
    constexpr std::uint32_t firstTexture = 4;
    commands.bindShaders(DkStageFlag_Compute, { shader.get() });
    std::uint32_t binding = firstTexture;
    for (const std::uint32_t slot : sampled)
        commands.bindTextures(DkStage_Compute, binding++, dkMakeTextureHandle(slot, 0));
    commands.bindImages(DkStage_Compute, 0, dkMakeImageHandle(output.stored));
    commands.dispatchCompute((output.size.width + groupSize - 1) / groupSize,
        (output.size.height + groupSize - 1) / groupSize, 1);
    commands.barrier(DkBarrier_Primitives, DkInvalidateFlags_Image);
}

void BlockMatchGenerator::recordMotion(dk::CmdBuf commands, const Job& job, const Planes& earlier,
    const Planes& later)
{
    const std::array<dk::ImageDescriptor, inputCount> inputs{ earlier.luma, later.luma, earlier.chroma, later.chroma };
    commands.barrier(DkBarrier_Full, 0);
    stamp(commands, job, 0);
    commands.pushData(m_descriptors.gpuAddress(), inputs.data(), sizeof(inputs));
    commands.bindImageDescriptorSet(m_descriptors.gpuAddress(), m_descriptor_count);
    commands.bindSamplerDescriptorSet(m_sampler.gpuAddress(), 1);
    commands.barrier(DkBarrier_Full, DkInvalidateFlags_Image | DkInvalidateFlags_Descriptors | DkInvalidateFlags_Shader);

    for (std::size_t index = 0; index < levelCount; ++index)
    {
        Level& level = m_levels[index];
        dispatch(commands, m_shaders.shrink, { index == 0 ? earlierLuma : m_levels[index - 1].earlier.sampled },
            level.earlier);
        dispatch(commands, m_shaders.shrink, { index == 0 ? laterLuma : m_levels[index - 1].later.sampled }, level.later);
    }
    stamp(commands, job, 1);
    for (std::size_t index = levelCount; index-- > 0;)
    {
        Level& level = m_levels[index];
        const std::uint32_t coarser = m_levels[std::min(index + 1, levelCount - 1)].settled.sampled;
        commands.bindUniformBuffer(DkStage_Compute, 3, m_search_levels.gpuAddress() + index * DK_UNIFORM_BUF_ALIGNMENT,
            DK_UNIFORM_BUF_ALIGNMENT);
        dispatch(commands, m_shaders.search, { level.earlier.sampled, level.later.sampled, coarser }, level.found);
        dispatch(commands, m_shaders.settle, { level.found.sampled }, level.settled);
    }
    stamp(commands, job, 2);
    const Level& finest = m_levels.front();
    dispatch(commands, m_shaders.choose, { finest.earlier.sampled, finest.later.sampled, finest.settled.sampled }, m_chosen);
    stamp(commands, job, 3);
}

void BlockMatchGenerator::recordOutput(dk::CmdBuf commands, const Output& output, std::uint32_t index,
    std::uint32_t count)
{
    commands.bindUniformBuffer(DkStage_Compute, 3,
        m_moments.gpuAddress() + momentIndex(index, count) * DK_UNIFORM_BUF_ALIGNMENT, DK_UNIFORM_BUF_ALIGNMENT);
    dispatch(commands, m_shaders.buildLuma, { earlierLuma, laterLuma, m_chosen.sampled }, output.luma);
    dispatch(commands, m_shaders.buildChroma, { earlierChroma, laterChroma, m_chosen.sampled }, output.chroma);
}

auto BlockMatchGenerator::between(const Planes& earlier, const Planes& later, std::uint32_t count)
    -> std::vector<Between>
{
    Job& job = m_jobs[m_next];
    if (count == 0 || (job.pending && job.done.wait(0) != DkResult_Success))
        return {};
    m_next = (m_next + 1) % jobCount;
    const std::uint32_t made = std::min(count, m_most_between);
    job.commands.clear();
    job.commands.addMemory(job.commandMemory.memblock(), job.commandMemory.offset(), commandBytes);
    recordMotion(job.commands, job, earlier, later);
    std::vector<Between> betweens;
    for (std::uint32_t index = 0; index < made; ++index)
    {
        Output& output = job.outputs[index];
        recordOutput(job.commands, output, index, made);
        if (index + 1 == made)
            stamp(job.commands, job, stampCount - 1);
        m_queue.submitCommands(job.commands.finishList());
        m_queue.signalFence(output.ready, true);
        m_queue.flush();
        betweens.push_back(Between{ .planes = output.planes, .ready = output.ready });
    }
    m_queue.signalFence(job.done, true);
    m_queue.flush();
    job.pending = true;
    job.measured = false;
    return betweens;
}

}
