using System;
using System.IO;
using System.IO.Pipes;
using System.Text;
using System.Threading;

namespace WmrSimHost
{
    // One JSON command per connection on \\.\pipe\WmrSimHost: the client writes one line and
    // reads one line back.
    internal static class Pipe
    {
        public const string Name = "WmrSimHost";
        private const int ReplyTimeoutMs = 30000;
        private static readonly Encoding Utf8 = new UTF8Encoding(false);

        public static Thread StartServer(CommandQueue queue)
        {
            var thread = new Thread(() => Serve(queue)) { IsBackground = true, Name = "pipe server" };
            thread.Start();
            return thread;
        }

        private static void Serve(CommandQueue queue)
        {
            while (true)
            {
                using (var server = new NamedPipeServerStream(Name, PipeDirection.InOut, 1))
                {
                    server.WaitForConnection();
                    try { Answer(server, queue); }
                    catch (IOException) { /* the client went away */ }
                }
            }
        }

        private static void Answer(Stream stream, CommandQueue queue)
        {
            var reader = new StreamReader(stream, Utf8, false, 4096, true);
            var writer = new StreamWriter(stream, Utf8, 4096, true) { AutoFlush = true };
            string request = reader.ReadLine();
            if (request == null) return;
            var reply = queue.Submit(request);
            writer.WriteLine(reply.Wait(ReplyTimeoutMs) ? reply.Result : Reply.Error("the host did not answer in time"));
        }

        public static string Send(string json, int connectTimeoutMs = 3000)
        {
            using (var client = new NamedPipeClientStream(".", Name, PipeDirection.InOut))
            {
                try { client.Connect(connectTimeoutMs); }
                catch (TimeoutException) { return Reply.Error("WmrSimHost is not running"); }
                var writer = new StreamWriter(client, Utf8, 4096, true) { AutoFlush = true };
                var reader = new StreamReader(client, Utf8, false, 4096, true);
                writer.WriteLine(json.Replace("\r", " ").Replace("\n", " "));
                return reader.ReadLine() ?? Reply.Error("no reply");
            }
        }
    }
}
