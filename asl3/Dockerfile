# AllStarLink 3 (Debian 12) als Container – z.B. für Ubuntu-Hosts,
# auf denen die ASL3-Pakete nicht direkt installierbar sind.
FROM debian:bookworm-slim
ENV DEBIAN_FRONTEND=noninteractive
RUN apt-get update && apt-get install -y wget ca-certificates procps nano \
 && cd /tmp && wget -q https://repo.allstarlink.org/public/asl-apt-repos.deb12_all.deb \
 && dpkg -i asl-apt-repos.deb12_all.deb && apt-get update \
 && apt-get install -y asl3 asl3-update-nodelist \
 && apt-get clean && rm -rf /var/lib/apt/lists/*
CMD ["sh","-c","mkdir -p /var/run/asterisk && chown asterisk:asterisk /var/run/asterisk && exec /usr/sbin/asterisk -f -U asterisk -G asterisk -vvv"]
