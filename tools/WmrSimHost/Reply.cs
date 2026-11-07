using System.Collections.Generic;

namespace WmrSimHost
{
    // Replies are one JSON line: {"ok":true,"result":...} or {"ok":false,"error":"..."}.
    internal static class Reply
    {
        public static string Ok(object result) =>
            JsonArgs.Serialize(new Dictionary<string, object> { ["ok"] = true, ["result"] = result });

        public static string Error(string message) =>
            JsonArgs.Serialize(new Dictionary<string, object> { ["ok"] = false, ["error"] = message });
    }
}
