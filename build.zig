const std = @import("std");

pub fn build(b: *std.Build) void {
    const target = b.standardTargetOptions(.{});
    const optimize = b.standardOptimizeOption(.{});

    const jagger_mod = b.createModule(.{
        .target = target,
        .optimize = optimize,
        .link_libcpp = true,
    });
    const header = b.addConfigHeader(.{
        .style = .{ .autoconf_at = b.path("config.h.in") },
    }, .{});
    jagger_mod.addConfigHeader(header);
    jagger_mod.addCSourceFiles(.{
        .root = b.path("src"),
        .files = &.{ "jagger.cc", "jagger.h", "ccedar_core.h" },
    });
    const jagger_exe = b.addExecutable(.{ .name = "jagger", .root_module = jagger_mod });
    b.installArtifact(jagger_exe);

    // const trainer_mod = b.createModule(.{
    //     .target = target,
    //     .optimize = optimize,
    //     .link_libcpp = true,
    // });
    // trainer_mod.addCSourceFiles(.{
    //     .root = b.path("src"),
    //     .files = &.{ "train_jagger.cc", "ccedar_core.h" },
    // });
    // const trainer_exe = b.addExecutable(.{ .name = "train_jagger", .root_module = trainer_mod });
    // b.installArtifact(trainer_exe);
}
