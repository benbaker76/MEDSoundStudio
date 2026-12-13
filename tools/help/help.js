// MED SoundStudio's help (tools/modernize_help.py): draws MED Main Help's
// contents tree (main/toc.js) in the sidebar, the page marked and its
// branches open.
(function () {
  var side = document.querySelector('.sidebar[data-toc]');
  var host = document.getElementById('toc');
  if (!side || !host || !window.MED_TOC) return;
  var here = side.getAttribute('data-toc').toLowerCase();     // e.g. "source/ebank.htm"
  var root = side.getAttribute('data-root');                   // the path to main/
  function same(h) { return h && h.toLowerCase() === here; }
  function contains(node) {
    if (same(node.h)) return true;
    for (var i = 0; i < node.c.length; i++) if (contains(node.c[i])) return true;
    return false;
  }
  function link(node) {
    var a = document.createElement('a');
    a.textContent = node.t;
    if (node.h) a.href = root + node.h;
    if (same(node.h)) a.className = 'current';
    return a;
  }
  function list(nodes, top) {
    var ul = document.createElement('ul');
    nodes.forEach(function (n) {
      var li = document.createElement('li');
      if (n.c.length) {
        var d = document.createElement('details');
        if (top && nodes.length < 3 || contains(n)) d.open = true;
        var s = document.createElement('summary');
        s.appendChild(n.h ? link(n) : document.createTextNode(n.t));
        d.appendChild(s);
        d.appendChild(list(n.c, false));
        li.appendChild(d);
      } else {
        li.appendChild(link(n));
      }
      ul.appendChild(li);
    });
    return ul;
  }
  host.appendChild(list(window.MED_TOC, true));
  var cur = host.querySelector('a.current');
  if (cur) cur.scrollIntoView({ block: 'center' });
})();
