var xhrRequest = function (url, type, callback) {
  var xhr = new XMLHttpRequest();
  xhr.onload = function () {
    callback(this.responseText);
  };
  xhr.open(type, url);
  xhr.send();
};

function locationSuccess(pos) {
  var url = 'https://api.open-meteo.com/v1/forecast?' +
      'latitude=' + pos.coords.latitude +
      '&longitude=' + pos.coords.longitude +
      '&current=temperature_2m';

  xhrRequest(url, 'GET', function(responseText) {
    try {
      var json = JSON.parse(responseText);
      var temperature = Math.round(json.current.temperature_2m);

      Pebble.sendAppMessage(
        { 'TEMPERATURE': temperature },
        function(e) { console.log('Temperature sent: ' + temperature); },
        function(e) { console.log('Error sending temperature!'); }
      );
    } catch (e) {
      console.log('Error parsing weather response: ' + e.message);
    }
  });
}

function locationError(err) {
  console.log('Error requesting location!');
}

function getWeather() {
  navigator.geolocation.getCurrentPosition(
    locationSuccess,
    locationError,
    { timeout: 15000, maximumAge: 60000 }
  );
}

Pebble.addEventListener('ready', function(e) {
  getWeather();
});

Pebble.addEventListener('appmessage', function(e) {
  if (e.payload['REQUEST_WEATHER']) {
    getWeather();
  }
});
