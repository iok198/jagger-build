const std = @import("std");

pub fn main(init: std.process.Init) !void {
    const io = init.io;
    const gpa = init.gpa;
    const cwd = std.Io.Dir.cwd();

    var args_iter = init.minimal.args.iterate();
    _ = args_iter.next();
    const dict_file_path = args_iter.next().?;
    const dict_dir_path = args_iter.next().?;
    const model = args_iter.next().?;

    std.debug.print("Dict dir: {s}\n", .{dict_dir_path});
    std.debug.print("Dict out: {s}\n", .{dict_file_path});
    std.debug.print("Model: {s}\n", .{model});

    const dict_file = try cwd.createFile(io, dict_file_path, .{});
    defer dict_file.close(io);
    var buffer: [1024]u8 = undefined;
    var dict_writer = dict_file.writer(io, buffer[0..]);

    const dict_dir = try cwd.openDir(io, dict_dir_path, .{
        .iterate = true,
        .access_sub_paths = true,
    });
    defer dict_dir.close(io);
    var dict_iter = dict_dir.iterate();
    var csv_files: std.ArrayList([]const u8) = try .initCapacity(gpa, 10);
    defer csv_files.deinit(gpa);

    while (dict_iter.next(io)) |entry| {
        const file = entry orelse break;

        if (file.kind == .file and std.mem.eql(u8, ".csv", std.fs.path.extension(file.name))) {
            try csv_files.append(gpa, file.name);
        }
    } else |err| {
        std.debug.print("Error: {}\n", .{err});
        std.process.exit(1);
    }

    std.mem.sort([]const u8, csv_files.items, {}, lessThan);
    for (csv_files.items) |file_name| {
        const file = try dict_dir.openFile(io, file_name, .{});
        defer file.close(io);
        var file_buffer: [1024]u8 = undefined;
        var reader = file.readerStreaming(io, file_buffer[0..]);
        _ = try reader.interface.streamRemaining(&dict_writer.interface);
        try dict_writer.interface.flush();
    }
}

fn lessThan(_: void, left: []const u8, right: []const u8) bool {
    return std.mem.order(u8, left, right) == .lt;
}
