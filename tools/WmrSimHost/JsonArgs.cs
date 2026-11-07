using System;
using System.Collections;
using System.Collections.Generic;
using System.Globalization;
using System.Web.Script.Serialization;

namespace WmrSimHost
{
    // Typed reads from one parsed JSON command object.
    internal sealed class JsonArgs
    {
        private static readonly JavaScriptSerializer Serializer = new JavaScriptSerializer();
        private readonly IDictionary<string, object> _values;

        private JsonArgs(IDictionary<string, object> values)
        {
            _values = values;
        }

        public static JsonArgs Parse(string json)
        {
            if (!(Serializer.DeserializeObject(json) is IDictionary<string, object> values))
                throw new ArgumentException("a command must be a JSON object");
            return new JsonArgs(values);
        }

        public static string Serialize(object value) => Serializer.Serialize(value);

        public bool Has(string key) => _values.ContainsKey(key);

        public string String(string key, string fallback = null) =>
            _values.TryGetValue(key, out object v) && v != null ? Convert.ToString(v, CultureInfo.InvariantCulture) : fallback;

        public float Float(string key, float fallback = 0f) =>
            _values.TryGetValue(key, out object v) && v != null ? Convert.ToSingle(v, CultureInfo.InvariantCulture) : fallback;

        public bool Bool(string key, bool fallback = false) =>
            _values.TryGetValue(key, out object v) && v is bool b ? b : fallback;

        public string Required(string key) =>
            String(key) ?? throw new ArgumentException($"\"{key}\" is required");

        // A JSON number array of the given length, for example "position": [x, y, z].
        public float[] Floats(string key, int count)
        {
            if (!_values.TryGetValue(key, out object v) || !(v is IList list) || list.Count != count)
                throw new ArgumentException($"\"{key}\" must be an array of {count} numbers");
            var result = new float[count];
            for (int i = 0; i < count; i++) result[i] = Convert.ToSingle(list[i], CultureInfo.InvariantCulture);
            return result;
        }
    }
}
