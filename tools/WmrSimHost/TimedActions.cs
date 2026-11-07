using System;
using System.Collections.Generic;
using System.Diagnostics;

namespace WmrSimHost
{
    // Actions due at a later time, run by the main loop: for example releasing a button that a
    // command pressed for a given number of milliseconds.
    internal sealed class TimedActions
    {
        private readonly Stopwatch _clock = Stopwatch.StartNew();
        private readonly List<KeyValuePair<long, Action>> _actions = new List<KeyValuePair<long, Action>>();

        public void After(int milliseconds, Action action)
        {
            _actions.Add(new KeyValuePair<long, Action>(_clock.ElapsedMilliseconds + milliseconds, action));
        }

        public void RunDue()
        {
            long now = _clock.ElapsedMilliseconds;
            var due = _actions.FindAll(a => a.Key <= now);
            _actions.RemoveAll(a => a.Key <= now);
            foreach (var action in due) action.Value();
        }
    }
}
