/* Shared float-preserving JSON serializer for VCV Rack patches (PackOne GLUE/GOTO real tokens). */
(function (root) {
  const REAL_KEYS = new Set(['x', 'y', 'width', 'size', 'angle', 'skew', 'opacity', 'zoom']);
  function rackJSON(value, indent = 2) {
    return JSON.stringify(
      value,
      function (key, val) {
        if (REAL_KEYS.has(key) && typeof val === 'number' && Number.isInteger(val)) {
          return '__SC_REAL__' + val + '.0__';
        }
        return val;
      },
      indent
    ).replace(/"__SC_REAL__(-?\d+\.0)__"/g, '$1');
  }
  if (typeof module !== 'undefined' && module.exports) {
    module.exports = { rackJSON };
  } else {
    root.rackJSON = rackJSON;
  }
})(typeof globalThis !== 'undefined' ? globalThis : this);
