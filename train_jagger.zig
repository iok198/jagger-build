const std = @import("std");
const cwd = std.Io.Dir.cwd();
const Allocator = std.mem.Allocator;

pub fn main(init: std.process.Init) !void {
    const io = init.io;
    const arena = init.arena;
    const gpa = arena.allocator();

    var args_iter = init.minimal.args.iterate();
    _ = args_iter.next();
    const dict_file_path = args_iter.next().?;
    const train_file_path = args_iter.next().?;
    const dict_dir_path = args_iter.next().?;
    const train_dir_path = args_iter.next().?;

    try generateDict(gpa, io, dict_file_path, dict_dir_path);
    try processCorpus(gpa, io, train_file_path, train_dir_path);
}

fn processCorpus(gpa: Allocator, io: std.Io, train_file_path: []const u8, train_dir_path: []const u8) !void {
    const train_file = try cwd.createFile(io, train_file_path, .{});
    defer train_file.close(io);
    var buffer: [1024]u8 = undefined;
    var train_writer = train_file.writer(io, buffer[0..]);

    const knp_path = try std.fs.path.join(gpa, &.{ train_dir_path, "knp" });
    const knp_dir = try cwd.openDir(io, knp_path, .{
        .iterate = true,
        .access_sub_paths = true,
    });
    defer knp_dir.close(io);
    const dirs = try getSorted(gpa, io, &knp_dir, .directory);

    for (dirs.items) |dir_name| {
        var dir = try knp_dir.openDir(io, dir_name, .{ .iterate = true, .access_sub_paths = true });
        defer dir.close(io);
        const file_names = try getSorted(gpa, io, &dir, .{ .file = ".knp" });

        for (file_names.items) |file_name| {
            const knp_file = try dir.openFile(io, file_name, .{});
            defer knp_file.close(io);
            var file_buffer: [1024]u8 = undefined;
            var reader = knp_file.readerStreaming(io, file_buffer[0..]);
            while (true) {
                const line = try reader.interface.takeDelimiter('\n') orelse break;
                try processLine(line, &train_writer.interface);
            }
            try train_writer.interface.flush();
        }
    }
}

fn processLine(line: []const u8, writer: *std.Io.Writer) !void {
    switch (line[0]) {
        '*', '+', '#' => return,
        'E' => _ = try writer.print("{s}\n", .{line}),
        else => {
            var space_iter = std.mem.splitScalar(u8, line, ' ');
            const surface = space_iter.next().?;
            const reading = space_iter.next().?;
            const lemma = space_iter.next().?;
            const pos = space_iter.next().?;

            if (std.mem.eql(u8, "未定義語", pos)) {
                try writer.print(
                    "{s}\t名詞,普通名詞,*,*,{s},{s},*\n",
                    .{ surface, lemma, reading },
                );

                return;
            }
            _ = space_iter.next();
            const subcat_1 = space_iter.next() orelse "*";
            _ = space_iter.next();
            const subcat_2 = space_iter.next() orelse "*";
            _ = space_iter.next();
            const subcat_3 = space_iter.next() orelse "*";
            _ = space_iter.next();
            try writer.print(
                "{s}\t{s},{s},{s},{s},{s},{s},*\n",
                .{ surface, pos, subcat_1, subcat_2, subcat_3, lemma, reading },
            );
        },
    }
}

fn generateDict(gap: Allocator, io: std.Io, dict_file_path: []const u8, dict_dir_path: []const u8) !void {
    const dict_file = try cwd.createFile(io, dict_file_path, .{});
    defer dict_file.close(io);
    var buffer: [1024]u8 = undefined;
    var dict_writer = dict_file.writer(io, buffer[0..]);

    const dict_dir = try cwd.openDir(io, dict_dir_path, .{
        .iterate = true,
        .access_sub_paths = true,
    });
    defer dict_dir.close(io);
    const csv_files = try getSorted(gap, io, &dict_dir, .{ .file = ".csv" });

    for (csv_files.items) |file_name| {
        const file = try dict_dir.openFile(io, file_name, .{});
        defer file.close(io);
        var file_buffer: [1024]u8 = undefined;
        var reader = file.readerStreaming(io, file_buffer[0..]);
        _ = try reader.interface.streamRemaining(&dict_writer.interface);
        try dict_writer.interface.flush();
    }
}

fn getSorted(
    gpa: Allocator,
    io: std.Io,
    dir: *const std.Io.Dir,
    search_type: union(enum) {
        directory,
        file: []const u8,
    },
) !std.ArrayList([]const u8) {
    var entries: std.ArrayList([]const u8) = try .initCapacity(gpa, 30);
    errdefer entries.deinit(gpa);
    var dir_iter = dir.iterate();

    while (try dir_iter.next(io)) |entry| {
        switch (search_type) {
            .directory => if (entry.kind != .directory) continue,
            .file => |ext| if (entry.kind != .file or !std.mem.eql(u8, ext, std.fs.path.extension(entry.name))) continue,
        }
        try entries.append(gpa, try gpa.dupe(u8, entry.name));
    }
    std.mem.sort([]const u8, entries.items, {}, lessThan);

    return entries;
}

fn lessThan(_: void, left: []const u8, right: []const u8) bool {
    return std.mem.order(u8, left, right) == .lt;
}
