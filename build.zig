const std = @import("std");

pub fn build(b: *std.Build) void {
    const target = b.standardTargetOptions(.{});
    const optimize = b.standardOptimizeOption(.{});

    const ccedar = b.addLibrary(.{
        .name = "ccedar_core",
        .root_module = b.createModule(.{
            .target = target,
            .optimize = optimize,
            .link_libcpp = true,
        }),
    });
    ccedar.root_module.addCSourceFile(.{
        .file = b.path("src/ccedar_core.h"),
        .language = .cpp,
    });

    const trainer_mod = b.createModule(.{
        .target = target,
        .optimize = optimize,
        .link_libcpp = true,
    });
    trainer_mod.linkLibrary(ccedar);
    trainer_mod.addCMacro("NUM_POS_FIELD", "4");
    trainer_mod.addCSourceFile(.{ .file = b.path("src/train_jagger.cc") });
    const trainer_exe = b.addExecutable(.{ .name = "train_jagger", .root_module = trainer_mod });
    b.installArtifact(trainer_exe);

    // const jagger_mod = b.createModule(.{
    //     .target = target,
    //     .optimize = optimize,
    //     .link_libcpp = true,
    // });
    // jagger_mod.linkLibrary(ccedar);
    // jagger_mod.addCSourceFiles(.{
    //     .root = b.path("src"),
    //     .files = &.{ "jagger.cc", "jagger.h" },
    //     .language = .cpp,
    // });
    // const jagger_exe = b.addExecutable(.{ .name = "jagger", .root_module = jagger_mod });
    // b.installArtifact(jagger_exe);
}
