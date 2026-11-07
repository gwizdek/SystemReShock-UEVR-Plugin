using System.Collections.Concurrent;
using System.Threading.Tasks;

namespace WmrSimHost
{
    // Hands commands from the pipe thread to the host's main thread, which makes every SDK call.
    internal sealed class CommandQueue
    {
        internal sealed class Pending
        {
            public string Json { get; }
            public TaskCompletionSource<string> Reply { get; } =
                new TaskCompletionSource<string>(TaskCreationOptions.RunContinuationsAsynchronously);

            public Pending(string json)
            {
                Json = json;
            }
        }

        private readonly BlockingCollection<Pending> _queue = new BlockingCollection<Pending>();

        public Task<string> Submit(string json)
        {
            var pending = new Pending(json);
            _queue.Add(pending);
            return pending.Reply.Task;
        }

        public bool TryTake(out Pending pending, int timeoutMs) => _queue.TryTake(out pending, timeoutMs);
    }
}
